# Android build

The app is SDL's `SDLActivity` hosting the game, built by Android Studio from the repo-root
`CMakeLists.txt` as `libmain.so` (SDL linked in). Like the Windows and Linux releases, the APK
carries the compiled game code but nothing from the disc: the build fails if a file in it is
named like a disc image or an Xbox executable.

## One-time setup

1. **The desktop version first, with your disc** ([BUILDING.md](../BUILDING.md)): the Android
   build compiles the code `tools/recomp.py` generated there, in the desktop checkout's `gen/`.
   Regenerate there when it changes (after a new xboxrecomp patch, say); the Android build
   picks it up at its next build.

2. **A second checkout for Android**, so the desktop one keeps its own build files:

       git clone --recurse-submodules https://github.com/wootbeer/gvrecomp gvrecomp-android

3. **Android Studio, SDK Manager, SDK Tools** (tick "Show Package Details"):
   NDK **28.2.13676358** and CMake **3.31.6**. Gradle tries to install these itself when
   missing, but the SDK Manager is the reliable way.

4. **`android/local.properties`** (Android Studio creates it with `sdk.dir`; it isn't
   committed). Add the desktop checkout, with forward slashes:

       gunvalkyrie.desktopDir=C:/dev/gvrecomp

   (`local.properties.example` shows the whole file.) Without it, or without `gen/` there,
   the build stops and says so.

## Build and run

Open the `android/` folder of the Android checkout in Android Studio, let the Gradle sync
finish, pick the device (USB debugging on), press **Run**. The debug build compiles the game
optimised (with debug info), so the first build takes a while.

After that: `git pull` (and `git submodule update --init --recursive` if a submodule moved),
then Run.

From a terminal instead: `gradlew assembleDebug` in `android/` (the APK lands in
`app/build/outputs/apk/debug/`).

Requirements: Android 11 or newer (API 30), 64-bit ARM, Vulkan 1.1.

The game files are chosen in the game's own setup at the first start: **Disc image...** opens
the system file picker; the image's files are copied into the app's private storage (excluded
from backups and device transfers), so the image itself can be deleted afterwards.

Back (the system one, not a controller's) opens and closes the options menu (F1 on PC); the
menu's Quit closes the app. Saves and settings are in the app's storage too.

On-screen touch controls show while no controller is connected (Options > Controls > Touch
controls: Auto, Always or Off, their size and opacity). The left stick moves; the right
stick aims (and turns, with Modern right stick). FIRE, JUMP and BOOST are the right
trigger, the left trigger and the left stick's click; Y, X and B (above the left stick) are
the weapons and the grapple; MAP and TIMER are White and Black; R3 is the right stick's
click, SPECIAL both clicks (the special attack), 180 the quick turn. MENU opens the options.

On a phone, the game's busiest threads are kept on its fast cores (through Android's
performance hints where the phone supports them), so it keeps 60 fps where it can; the log
says which every 10 seconds. With a Mali GPU (most Samsung Exynos and MediaTek phones), draws
wait for their own pipelines rather than the shared ones, which Mali's driver can take
forever to make.

After a crash the next start offers to share the log; it can be shared any time by
long-pressing the app icon, **Share log**.

Played on a Retroid Pocket 6 (Snapdragon 8 Gen 2): 60 fps at 2x on the phone's own driver,
but Frame interp. reaches only 60-80 on its 120 Hz screen and 4x drops to about 27 (Qualcomm's
driver submits slowly). On Snapdragon, pick a Turnip zip in Options > Advanced > GPU driver:
on the same device Orta Recomp holds 120 interpolating at 2x with it. Lossless Scaling's frame
generation is PC only.

## Release build

Signed with your own release key, so updates install over each other (by hand or with an
updater such as Obtainium, which takes the APK from the GitHub release). Every release must
be signed with the same key and have a higher `versionCode`: both it and `versionName` come
from the version in `CMakeLists.txt` (0.1.12 is versionCode 112), so raising that for a PC
release raises the APK's too.

One-time: make the key with the `keytool` that comes with Android Studio, outside the repo,
and back the `.jks` file and its password up (a lost key means users must uninstall to
update):

    mkdir C:\keys
    & "C:\Program Files\Android\Android Studio\jbr\bin\keytool.exe" -genkeypair -v -keystore C:\keys\gunvalkyrie-release-key.jks -alias gunvalkyrie -keyalg RSA -keysize 4096 -validity 36500

Then copy `keystore.properties.example` to `keystore.properties` here and fill in the
passwords (gitignored). `gradlew assembleRelease` makes
`app/build/outputs/apk/release/GunValkyrieRecomp-v<version>-android.apk`.
