# Current state

v0.0.1, set-up. The repository was set up from Mad Dash Recomp (branch
claude/jolly-fermat-x41j47, itself from Orta Recomp v0.1.15): launcher,
game-file picker (ISO or folder), F1 menu, settings, renderer, mixer,
crash reports, Android project and the 48 xboxrecomp patches, renamed for
GunValkyrie (`GunValkyrieRecomp`, `gvrecomp.ini`, `GVR_*`, `gvr_*`,
Android package `io.github.wootbeer.gvrecomp`). The game recompiles
(12,258 functions, 0 failed), builds, and boots in the cloud as far as
the real XDK Direct3D waiting on the GPU (`docs/gunvalkyrie-facts.md`,
first boot). No XDK hook is re-addressed yet, so it cannot draw. Facts: `docs/gunvalkyrie-facts.md`.

## How it fits together

- `tools/recomp.py`: the USA `default.xbe` (or the ISO) -> `gen/` through
  xboxrecomp and patches 0001-0048. `.data`, `EFFDATA` and `DOLBY` are
  excluded from the code sweep. Two seeds from the first boot
  (`tools/gvr_seeds.json`).
- `src/xbe.c`, `tools/recomp.py`: title ID 5345000B, the one known dump
  hash and the section layout (keep the two in step).
- `src/guest/`: bring-up (`guest.c`), the dispatch (`program.c`, one
  program; `gunvalkyrie_names.h`), ICALL/UNIMPL diagnostics
  (`guest_manual.c`), crash reports, vertex programs on the CPU (`vsh.c`),
  Mad Dash's in-place reboot (`relaunch.c`; whether GunValkyrie
  relaunches itself is not known), the window and video calls the
  kernel layer makes (`video_hooks.c`), a 4:3-only `widescreen.c` and
  `hle_pending.c` (empty reboot resets until `src/hle/` provides them).
- `src/hle/`: empty. `src/reference/`: Mad Dash's and Orta's hooks at
  their own addresses, not built, not scanned. `docs/hle-port.md`.

## Next

1. Names for the library functions: `tools/xbe_match.py` against JSRF's
   XBE (same XDK 4134 and CRI builds) and/or the XbSymbolDatabase list
   (`build/xdk_symbols.txt`), both from the owner.
2. Keep collecting `[ICALL] Failed` lines into `tools/gvr_seeds.json`
   (`"observed": true`) as the boot gets further.
3. Direct3D in the usual order (`docs/hle-port.md`), then DirectSound,
   CRI ADX, input.
4. GunValkyrie's data files: what the disc holds (the folder check in
   `src/assets.c` asks for `Media`), save format.
5. Leftovers of the set-up: comments that tell Mad Dash's or Orta's
   history were kept where they explain why code is as it is (the mixer's
   mix-bin notes, the renderer's interpolation notes); the Android
   project (`android/`) is renamed but untested; the app icon is still
   Orta's dragon (`tools/make_icon.py`).

## Testing

- Cloud: gdb (`thread apply all bt`) on a stuck run names the game
  functions; lavapipe (`apt-get install mesa-vulkan-drivers`),
  `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`; `GVR_FAST=4`,
  `GVR_SCREENSHOT=dir`, `GVR_CAPTURE=frame`, `GVR_INPUT_SCRIPT` (they
  need the D3D and input hooks).
- Before pushing C changes, check that they build for Windows:
  `x86_64-w64-mingw32-gcc -fsyntax-only` on the changed files (package
  gcc-mingw-w64-x86-64, the include paths from `build/dev/build.ninja`).
  `windows.h` defines `far`, `near` and other words as macros.
- Windows: build from a Developer PowerShell; `--log run.log`, not
  PowerShell redirection. F12 captures a frame, F11 dumps threads.
