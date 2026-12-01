# Current state

v0.0.1, bring-up. The repository was set up from Mad Dash Recomp (branch
claude/jolly-fermat-x41j47, itself from Orta Recomp v0.1.15): launcher,
game-file picker (ISO or folder), F1 menu, settings, renderer, mixer,
crash reports, Android project and the 48 xboxrecomp patches, renamed for
GunValkyrie (`GunValkyrieRecomp`, `gvrecomp.ini`, `GVR_*`, `gvr_*`,
Android package `io.github.wootbeer.gvrecomp`). The game recompiles
(12,258 functions, 0 failed), builds, creates its device through our
renderer, opens controller port 1, and with the front end's data (the
owner's subset of `data\xbox\`) shows its logos, intro, title screen and
attract demo in the cloud; plays into Stage 1 on the owner's Windows PC.
DirectSound and CRI are in: sound plays on the owner's PC (heap crash
fixed by patch 0049; the CRI divide-by-zero at a new game by keeping
LOCK/UNLOCK to the count). Confirmed on the owner's PC since: widescreen
with HUD Edges (gauges, reticle, map, dialogue panel, pause dialogs, the
Rocket Dash), frame interpolation (smoke, waterfalls), the bump-mapped
water, Skip Logos. Facts: `docs/gunvalkyrie-facts.md`.

## How it fits together

- `tools/recomp.py`: the USA `default.xbe` (or the ISO) -> `gen/` through
  xboxrecomp and patches 0001-0050 (found here: 0049,
  NtAllocateVirtualMemory hands out whole pages; 0050, NtWriteFile
  answers STATUS_PENDING on an asynchronous handle, as NtReadFile does: the
  hard disk cache's writers were never closed, sharing violations on
  Windows). `.data`, `EFFDATA` and `DOLBY` are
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
- `src/hle/d3d_hle.c`: Orta Recomp's Direct3D (the API-level draw path,
  vertex programs, pixel shaders, render targets, lighting, immediate
  mode) back in 4134's form from Concept of Love's (render-state
  numbering, SetVertexShaderConstant, GetBackBuffer, KickOff, device
  offsets), at GunValkyrie's addresses from `tools/xbe_match.py` against
  JSRF's XBE; Orta's own game hooks left out (its inline vertices, HUD
  Edges, movie quad), Mad Dash's warm-reboot reset added. Every full
  replacement's pops checked against GunValkyrie's `ret N`.
- `src/hle/input_hle.c`: Mad Dash's (XGetDeviceChanges, reboot) plus
  Orta's GetCapabilities, SetState (rumble) and Poll, at GunValkyrie's
  addresses.
- `src/hle/dsound_hle.c`: Concept of Love's 4134 DirectSound on our mixer,
  for the 29 entry points the game calls (all named by XbSymbolDatabase;
  each `ret N` checked), Orta's SetMixBinVolumes, Mad Dash's reboot reset.
  Buffers only: no DirectSoundStream in GunValkyrie.
- `src/hle/cri_hle.c`: JSRF's CRI hooks (the same CRI build), at
  GunValkyrie's addresses: LOCK/UNLOCK as the nesting count alone (their
  kernel calls let the game thread destroy a stream handle under a vblank
  pass: divide by zero at 0x00144113 starting a new game), pass tracking,
  and CRI's idle thread (0x00140200) yielding the guest CPU each time round
  (without it the game hung at frame 3 once DirectSound worked).
- Widescreen (Aspect 16:9 / 21:9): `src/guest/widescreen.c` widens
  CMGameGL's projection and frustum (JSRF's way); the game reading its
  projection back (GetTransform) gets it unsqueezed (the Rocket Dash's
  picture size); `d3d_hle.c` narrows
  every screen-space draw back to 4:3 (`hud_squeeze`), full-width ones too
  when textured (pictures), not when flat (fades). HUD Edges puts each
  HUD draw out to the side its middle is on (a batch of quads holding
  several pieces, piece by piece: the big reticle shares the right
  gauge's batch and stays centred); in a menu, draws before its backdrop
  are the play screen and keep Edges; a translucent dark dimming (the map,
  the tutorial/dialogue panel) is no menu backdrop; a piece wider than
  half the screen goes to the edge it hugs, and draws inside it (the
  dialogue's text) go with it; a full-screen draw of one of the game's
  render targets (the Rocket Dash's haze) is the frame, not a picture; a
  fade from black is not a
  menu's dimming (the HUD went out to the edges in view as a stage's
  fade-in ended). Skip Logos: `src/guest/intro_skip.c`, a press during
  the boot logos ends them. Sticks: Modern (F1 > Controls, experimental,
  `src/guest/modern_sticks.c`): the left stick strafes, the right stick's
  x turns; seen in the cloud, not yet on the PC. Open: the camera-attached
  frame (the two dark pillars) stays at the 4:3 edges.
- Frame interpolation blends a texture matrix only if no offset stepped by
  a quarter of its axis's scale (flipbooks: the waterfalls).
- Bump mapping (`ff.frag`): (du, dv) from the previous texel's blue and
  green as signed bytes, filtered after the conversion (the water).
- Frame interpolation (the renderer's, Mad Dash's): it blends only frames
  marked for it, and the mark is now "the game set its 3D view up this
  frame" (CMGameGL's projection setter ran, ~3 times a gameplay frame;
  widescreen.c). 2D is never blended. Blended pictures checked in the
  cloud (GVR_CAPTURE_INTERP); smoothness to judge on the owner's PC.
- `src/hle/d3d_calltrace.c`: a tracing hook on each of the 73 D3D entry
  points the game calls (`GVR_D3D_TRACE=first-last` frames), made by
  `tools/gen_d3d_calltrace.py --symbols build/xdk_symbols.txt` (the
  owner's XbSymbolDatabase list, never committed).
- `src/reference/`: Mad Dash's and Orta's hooks at their own addresses,
  not built, not scanned, kept for reference.

## Next

1. Check the picture against the console (the owner's run on Windows, or
   xemu): the demo looked right in the cloud, nothing compared yet.
   Pre-transformed fog (d3d_hle.c pre_fog_from_z, fvf.vert) is shared
   renderer code: the same fix belongs in Orta Recomp, Mad Dash Recomp and
   Concept of Love.
2. The options screen from the title (full-height panels, and since a
   full-height panel everything after it in that frame) is fixed in the
   cloud, not yet confirmed on the PC. (The hard disk cache is done:
   no sharing violations in a 21-minute session on Windows after patch
   0050, and the cache is found again at the next boot.)
3. Keep collecting `[ICALL] Failed` lines into `tools/gvr_seeds.json`
   (`"observed": true`).
4. Platforms (the owner wants all three; Windows first):
   - Linux / Steam Deck: the game builds and runs on Linux already (every
     cloud test). For a release: build on Ubuntu 22.04 (glibc 2.35, runs
     on SteamOS), `tools/package.py` (tarball, libstdc++ linked in); SDL
     loads X11/Wayland, the sound server and Vulkan at run time, so no
     runtime beyond a Vulkan driver. The packaged tarball runs from an
     unpacked folder (cloud); package.py warns past glibc 2.35. Not yet
     tried: a Deck, Steam Input's gamepad.
   - Android: the project (`android/`) is renamed and has its icons, not
     built or tried yet; later.
5. Mad Dash Recomp's interpolation work after 2026-11-29 (pairing cost on
   big levels, terrain seams; its 432cc89..820ba5b) is not brought over:
   on the owner's PC pairing is never slow (no "pairing took" lines, 144
   fps shown), so it would only add risk. Take it if a level shows seams
   or slow pairing.
6. Leftovers of the set-up: comments that tell Mad Dash's or Orta's
   history were kept where they explain why code is as it is.

## Testing

- Cloud: gdb (`thread apply all bt`) on a stuck run names the game
  functions; lavapipe (`apt-get install mesa-vulkan-drivers`),
  `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`; `GVR_FAST=4`,
  `GVR_SCREENSHOT=dir` (`GVR_SCREENSHOT_FROM`/`_EVERY`), `GVR_CAPTURE=frame`,
  `GVR_INPUT_SCRIPT`, `GVR_NO_DRAW=1`, `GVR_HUD_LOG=frame` (each HUD
  draw's bounds and side). A new game reaches play near frame 3500 with
  `S="1500:start:8"` plus `:a:8` every 150 frames from 1650 to 6600.
- Before pushing C changes, check that they build for Windows:
  `x86_64-w64-mingw32-gcc -fsyntax-only` on the changed files (package
  gcc-mingw-w64-x86-64, the include paths from `build/dev/build.ninja`).
  `windows.h` defines `far`, `near` and other words as macros.
- Windows: build from a Developer PowerShell; `--log run.log`, not
  PowerShell redirection. F12 captures a frame, F11 dumps threads.
