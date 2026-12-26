cmake_minimum_required(VERSION 3.20)
project(GunValkyrieRecomp VERSION 0.1.5 LANGUAGES C CXX)

# GunValkyrie Recomp: a static recompilation of GunValkyrie (Xbox).
#
# The executable always builds. When generated code is present in GVR_GEN_DIR
# (tools/recomp.py writes it there from your own default.xbe), it is compiled
# in together with the xboxrecomp kernel layer. Without it you get the
# launcher alone, which is enough to test the game-file setup.

# src/gfx/shaders_spv.h is made by tools/compile_shaders.py and committed;
# nothing remakes it at build time. It records a hash of the shader sources:
# a warning when they changed since (an old copy of ff.frag or vsh.vert
# embedded there fails at run time, every setup and program then drawn by the
# interpreter). Run tools/compile_shaders.py after changing a shader.
file(GLOB GVR_SHADER_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders/*.vert"
                             "${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders/*.frag")
list(SORT GVR_SHADER_SOURCES)
set(GVR_SHADER_LISTING "")
foreach(shader ${GVR_SHADER_SOURCES})
    file(READ "${shader}" GVR_SHADER_TEXT)
    string(REPLACE "\r" "" GVR_SHADER_TEXT "${GVR_SHADER_TEXT}")
    string(SHA256 GVR_SHADER_HASH "${GVR_SHADER_TEXT}")
    get_filename_component(GVR_SHADER_NAME "${shader}" NAME)
    string(APPEND GVR_SHADER_LISTING "${GVR_SHADER_NAME}:${GVR_SHADER_HASH}\n")
endforeach()
string(SHA256 GVR_SHADERS_WANT "${GVR_SHADER_LISTING}")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders_spv.h" GVR_SHADERS_HAVE
     LIMIT_COUNT 1 REGEX "sources sha256: [0-9a-f]+")
string(REGEX MATCH "sha256: ([0-9a-f]+)" GVR_SHADERS_HAVE "${GVR_SHADERS_HAVE}")
set(GVR_SHADERS_HAVE "${CMAKE_MATCH_1}")
if(NOT GVR_SHADERS_HAVE STREQUAL GVR_SHADERS_WANT)
    message(WARNING "src/gfx/shaders_spv.h is older than src/gfx/shaders/: run "
        "tools/compile_shaders.py (needs glslangValidator) and rebuild.")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${GVR_SHADER_SOURCES}
             "${CMAKE_CURRENT_SOURCE_DIR}/src/gfx/shaders_spv.h")

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(GVR_RELEASE "A release build: no console window on Windows (tools/package.py)" OFF)
# Diagnosis of code that behaves differently under MSVC: drop its huge-
# function optimisation (see gvr_generated_options).
option(GVR_MSVC_HUGE "MSVC: /d2OptimizeHugeFunctions on the generated code" ON)

# The C runtime linked in, so the exe needs no Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

set(GVR_GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/gen" CACHE PATH
    "Directory holding the generated C from tools/recomp.py")

# ── SDL3 (window, dialogs, file I/O, later rendering/audio/input) ────────

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
# Our changes to SDL (patches/SDL/), kept here only: the Vulkan objects
# behind SDL's GPU device, for frame generation (lsfg_present.cpp).
# Applied once; re-running configure finds them already in place.
find_package(Git QUIET)
file(GLOB GVR_SDL_PATCHES "${CMAKE_CURRENT_SOURCE_DIR}/patches/SDL/*.patch")
list(SORT GVR_SDL_PATCHES)
foreach(patch ${GVR_SDL_PATCHES})
    execute_process(
        COMMAND ${GIT_EXECUTABLE} apply --reverse --check "${patch}"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/external/SDL"
        RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
    if(NOT already EQUAL 0)
        execute_process(
            COMMAND ${GIT_EXECUTABLE} apply "${patch}"
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/external/SDL"
            RESULT_VARIABLE failed)
        if(failed)
            message(FATAL_ERROR "Could not apply ${patch} to external/SDL. "
                "Reset it with: git -C external/SDL checkout -- .")
        endif()
        message(STATUS "GunValkyrie Recomp: applied ${patch}")
    endif()
endforeach()
add_subdirectory(external/SDL EXCLUDE_FROM_ALL)

# CHD disc images (src/xiso.c): libchdr, static, without its tests.
set(CHDR_WANT_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/libchdr EXCLUDE_FROM_ALL)

# ── Launcher ─────────────────────────────────────────────────────────────

# On Android the game is libmain.so, which SDL's SDLActivity loads and whose
# SDL_main it calls (SDL_main.h renames main); SDL itself is linked in.
if(ANDROID)
    add_library(GunValkyrieRecomp SHARED)
    set_target_properties(GunValkyrieRecomp PROPERTIES OUTPUT_NAME main)
    # The on-screen touch controls (descore's touch module, drawn by
    # android/'s TouchControlsView; no GL here).
    target_sources(GunValkyrieRecomp PRIVATE
        src/android/android_perf.c
        src/android/touch_controls.c
        src/android/descore/touch/descore_touch.c)
    set_source_files_properties(src/android/descore/touch/descore_touch.c
        PROPERTIES COMPILE_DEFINITIONS DESCORE_TOUCH_NO_GL)
    # A custom Vulkan driver (Adreno: Turnip) chosen in the options, loaded
    # with libadrenotools (external/libadrenotools, BSD-2-Clause) in place of
    # the system's: src/android/gpu_driver/ (shared with other projects) and
    # android_gpu.c; SDL takes it through patches/SDL/0003. Its hook
    # libraries, libhook_impl.so and libmain_hook.so, go in the APK too
    # (android/app/build.gradle.kts).
    add_subdirectory(external/libadrenotools ${CMAKE_BINARY_DIR}/adrenotools EXCLUDE_FROM_ALL)
    target_sources(GunValkyrieRecomp PRIVATE
        src/android/android_gpu.c
        src/android/gpu_driver/gpu_driver.c)
    target_link_libraries(GunValkyrieRecomp PRIVATE adrenotools)
else()
    add_executable(GunValkyrieRecomp)
endif()
target_sources(GunValkyrieRecomp PRIVATE
    src/main.c
    src/config.c
    src/input_map.c
    src/assets.c
    src/setup_ui.c
    src/xiso.c
    src/xbe.c
    src/sha256.c
)
target_include_directories(GunValkyrieRecomp PRIVATE src)
# The commit built, in the log's first line (tools/cmake/commit.cmake, every build).
add_custom_target(gvr_commit
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${CMAKE_BINARY_DIR}/gvr_commit.h
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/cmake/commit.cmake
    BYPRODUCTS ${CMAKE_BINARY_DIR}/gvr_commit.h)
add_dependencies(GunValkyrieRecomp gvr_commit)
target_include_directories(GunValkyrieRecomp PRIVATE ${CMAKE_BINARY_DIR})
target_link_libraries(GunValkyrieRecomp PRIVATE SDL3::SDL3-static chdr-static)
target_compile_definitions(GunValkyrieRecomp PRIVATE GVR_VERSION="${PROJECT_VERSION}")
if(WIN32)
    enable_language(RC)
    target_sources(GunValkyrieRecomp PRIVATE icons/app.rc)
    # The resource compiler's output depends on the icon it embeds, which
    # the build does not see by itself: a build folder made before the icon
    # changed kept the old one (Orta Recomp's) in the executable.
    set_source_files_properties(icons/app.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icons/app.ico")
    # A console during development, so logs and --check output show;
    # releases have none (--log still writes the log).
    if(GVR_RELEASE)
        set_target_properties(GunValkyrieRecomp PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
endif()
if(GVR_RELEASE)
    target_compile_definitions(GunValkyrieRecomp PRIVATE GVR_RELEASE=1)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # The C++ runtime (frame generation) linked in, so the binary needs
        # only the C library, as before (SteamOS and older distributions).
        target_link_options(GunValkyrieRecomp PRIVATE -static-libstdc++ -static-libgcc)
    endif()
    if(MSVC)
        # Function pointers to the bodies, not incremental-link thunks: the
        # crash report names game functions from them.
        target_link_options(GunValkyrieRecomp PRIVATE /INCREMENTAL:NO)
    endif()
endif()

if(MSVC)
    target_compile_options(GunValkyrieRecomp PRIVATE /W4 /wd4100)
    target_compile_definitions(GunValkyrieRecomp PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(GunValkyrieRecomp PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ── Recompiled game code (optional until you have generated it) ──────────

if(EXISTS "${GVR_GEN_DIR}/recomp_dispatch.c")
    message(STATUS "GunValkyrie Recomp: generated code found in ${GVR_GEN_DIR}")

    # Only the parts of xboxrecomp we use. Its graphics, audio and input
    # libraries are replaced by our own SDL3 ones (later milestones), so they
    # are not built at all.
    set(XBOXRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/xboxrecomp")

    # Fixes we carry until they are merged upstream (patches/xboxrecomp/).
    # Applied once; re-running configure finds them already in place.
    find_package(Git QUIET)
    file(GLOB GVR_XBOXRECOMP_PATCHES "${CMAKE_CURRENT_SOURCE_DIR}/patches/xboxrecomp/*.patch")
    list(SORT GVR_XBOXRECOMP_PATCHES)
    foreach(patch ${GVR_XBOXRECOMP_PATCHES})
        execute_process(
            COMMAND ${GIT_EXECUTABLE} apply --reverse --check "${patch}"
            WORKING_DIRECTORY "${XBOXRECOMP_DIR}"
            RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
        if(NOT already EQUAL 0)
            execute_process(
                COMMAND ${GIT_EXECUTABLE} apply "${patch}"
                WORKING_DIRECTORY "${XBOXRECOMP_DIR}"
                RESULT_VARIABLE failed)
            if(failed)
                message(FATAL_ERROR "Could not apply ${patch} to external/xboxrecomp. "
                    "Reset it with: git -C external/xboxrecomp checkout -- .")
            endif()
            message(STATUS "GunValkyrie Recomp: applied ${patch}")
        endif()
    endforeach()
    add_subdirectory(${XBOXRECOMP_DIR}/src/platform ${CMAKE_BINARY_DIR}/xboxrecomp/platform)
    add_subdirectory(${XBOXRECOMP_DIR}/src/kernel ${CMAKE_BINARY_DIR}/xboxrecomp/kernel)

    # The generated code and our hooks are compiled with
    # src/guest/gunvalkyrie_names.h forced in first: the dispatch becomes
    # gunvalkyrie_recomp_lookup..., and src/guest/program.c routes the unprefixed
    # names the kernel layer calls to it (kept from Orta Recomp, which linked
    # two programs into one executable).
    function(gvr_force_include target header)
        if(MSVC)
            target_compile_options(${target} PRIVATE "/FI${header}")
        else()
            # SHELL: keeps "-include file" together: CMake drops a repeated
            # -include otherwise, and the second header's file name is then
            # taken for a source.
            target_compile_options(${target} PRIVATE "SHELL:-include \"${header}\"")
        endif()
    endfunction()
    file(GLOB GVR_GEN_SOURCES CONFIGURE_DEPENDS "${GVR_GEN_DIR}/*.c")
    # An object library rather than a static one: the kernel layer calls back
    # into the generated dispatch table and our hooks, a circular dependency
    # that single-pass linkers cannot resolve between static archives.
    # The XDK in place of the Xbox's (Direct3D, DirectSound, input):
    # src/hle/.
    file(GLOB GVR_HLE_SOURCES CONFIGURE_DEPENDS src/hle/*.c)
    # The generated code, src/hle/ and the game's own hooks (src/guest/).
    add_library(gvr_recomp OBJECT ${GVR_GEN_SOURCES} ${GVR_HLE_SOURCES}
        src/guest/guest_manual.c
        src/guest/video_hooks.c
        src/guest/widescreen.c
        src/guest/intro_skip.c src/guest/modern_sticks.c src/guest/start_mission.c src/guest/cheats.c)
    gvr_force_include(gvr_recomp "${CMAKE_CURRENT_SOURCE_DIR}/src/guest/gunvalkyrie_names.h")
    # The host's own code, the same whichever program runs.
    add_library(gvr_host OBJECT
        src/guest/crash_report.c
        src/guest/vsh.c
        src/audio/mixer.c
        src/audio/reverb.c
        src/gfx/renderer.c
        src/gfx/overlay.c
        src/gfx/vsh_spec.c
        src/gfx/xtex.c)
    target_include_directories(gvr_host PUBLIC "${GVR_GEN_DIR}" src)
    target_link_libraries(gvr_host PUBLIC xbox_kernel SDL3::SDL3-static)
    target_link_libraries(gvr_recomp PUBLIC gvr_host)
    if(WIN32)
        target_link_libraries(gvr_host PUBLIC dbghelp)
    endif()
    # glslang (external/glslang, pinned): the game's vertex programs made into
    # shaders of their own at run time (src/gfx/vsh_spec.c). The compiler
    # only: no optimizer, HLSL, tools or tests. Without it they are
    # interpreted on the GPU, as before.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/glslang/CMakeLists.txt")
        set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
        set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
        set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
        set(ENABLE_GLSLANG_JS OFF CACHE BOOL "" FORCE)
        set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
        set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
        set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
        set(ENABLE_PCH OFF CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIBS OFF)
        add_subdirectory(external/glslang ${CMAKE_BINARY_DIR}/glslang EXCLUDE_FROM_ALL)
        target_link_libraries(gvr_host PUBLIC glslang::glslang glslang::glslang-default-resource-limits)
        target_compile_definitions(gvr_host PRIVATE GVR_HAVE_GLSLANG=1)
        message(STATUS "GunValkyrie Recomp: vertex programs made into their own shaders (glslang)")
    else()
        message(STATUS "GunValkyrie Recomp: no external/glslang (git submodule update --init); "
                       "vertex programs are interpreted on the GPU")
    endif()
    # The vertex program interpreter rounds every operation, as the NV2A
    # does: no fused multiply-add (fp:precise is MSVC's default already).
    if(NOT MSVC)
        set_source_files_properties(src/guest/vsh.c PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
    endif()
    # The options for the generated code.
    function(gvr_generated_options target)
    if(MSVC)
        # /d2OptimizeHugeFunctions: MSVC leaves a function above its size
        # limit unoptimised (warning C4883, hidden by /w), and the generated
        # code has such functions -- the movie decoder among them ran so
        # slowly that movies fell to 20 fps and stopped (GCC and Clang have
        # no such limit). The build takes longer for it.
        target_compile_options(${target} PRIVATE /bigobj /w)
        if(GVR_MSVC_HUGE)
            target_compile_options(${target} PRIVATE /d2OptimizeHugeFunctions)
        endif()
    else()
        # The generated code reads guest memory through casted pointers and
        # relies on 32-bit wraparound, so neither assumption may be optimised on.
        target_compile_options(${target} PRIVATE
            -fno-strict-aliasing -fwrapv -w)
    endif()
    endfunction()
    gvr_generated_options(gvr_recomp)
    gvr_generated_options(gvr_host)

    # Lossless Scaling frame generation (lib/lsfg, from BattleTanx: Global
    # Assault Recompiled; the player's own Lossless.dll at run time). Its
    # shader translator needs SPIR-V's headers: the external/SPIRV-Headers
    # submodule (pinned, new enough), else GVR_SPIRV_HEADERS, the Vulkan
    # SDK's or the system's. Without any, the game builds without it.
    set(GVR_SPIRV_HEADERS "" CACHE PATH "Folder holding spirv/unified1/spirv.hpp (SPIRV-Headers' include)")
    set(GVR_SPIRV_FOUND "")
    # Not on Android: on the RP6 (Adreno 740) it took the GPU 40-68 ms a
    # frame at 1080p, more with a smaller flow scale (android/PLAN.md).
    foreach(dir "${GVR_SPIRV_HEADERS}" "${CMAKE_CURRENT_SOURCE_DIR}/external/SPIRV-Headers/include"
                "$ENV{VULKAN_SDK}/include" "$ENV{VULKAN_SDK}/Include" "/usr/include")
        if(NOT ANDROID AND NOT GVR_SPIRV_FOUND AND dir AND EXISTS "${dir}/spirv/unified1/spirv.hpp")
            set(GVR_SPIRV_FOUND "${dir}")
        endif()
    endforeach()
    if(GVR_SPIRV_FOUND)
        message(STATUS "GunValkyrie Recomp: Lossless Scaling frame generation built (SPIR-V headers in ${GVR_SPIRV_FOUND})")
        # Vulkan's headers as SDL carries them, and a stand-in for volk.
        add_library(gvr_vk STATIC src/gfx/vk/vk_load.c)
        target_include_directories(gvr_vk PUBLIC src/gfx/vk "${CMAKE_CURRENT_SOURCE_DIR}/external/SDL/src/video/khronos")
        target_compile_definitions(gvr_vk PUBLIC VK_NO_PROTOTYPES)
        target_link_libraries(gvr_vk PUBLIC SDL3::SDL3-static)
        set(LSFG_VULKAN_TARGET gvr_vk)
        set(LSFG_SPIRV_INCLUDE_DIR "${GVR_SPIRV_FOUND}")
        add_subdirectory(lib/lsfg ${CMAKE_BINARY_DIR}/lsfg)
        target_sources(gvr_host PRIVATE src/gfx/lsfg_present.cpp)
        target_compile_definitions(gvr_host PUBLIC GVR_HAVE_LSFG=1)
        target_link_libraries(gvr_host PUBLIC lsfg)
    elseif(ANDROID)
        message(STATUS "GunValkyrie Recomp: no Lossless Scaling frame generation on Android")
    else()
        message(STATUS "GunValkyrie Recomp: no SPIR-V headers (run git submodule update --init, or set GVR_SPIRV_HEADERS); "
                       "building without Lossless Scaling frame generation")
    endif()

    target_sources(GunValkyrieRecomp PRIVATE src/guest/guest.c src/guest/program.c src/guest/relaunch.c)
    target_compile_definitions(GunValkyrieRecomp PRIVATE GVR_HAVE_RECOMP=1)
    # Object libraries give their objects only to what links them directly.
    target_link_libraries(GunValkyrieRecomp PRIVATE gvr_recomp gvr_host)
else()
    message(STATUS "GunValkyrie Recomp: no generated code in ${GVR_GEN_DIR}; "
                   "building the launcher only (run tools/recomp.py first)")
endif()
