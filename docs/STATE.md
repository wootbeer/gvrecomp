# Current state

v0.1.4 (alpha); v0.1.0 was the first public release. The game recompiles (12,258
functions, 0 failed) and plays on Windows from the start through the
first stages, with sound, widescreen, frame interpolation and the F1
menu; nobody has played it through yet. Linux builds and runs (every
cloud test, and the release tarball); not tried on a Steam Deck. Android
plays on a Retroid Pocket 6 (120 fps at 1x-2x with Turnip). Facts about the game:
`docs/gunvalkyrie-facts.md`.

## How it fits together

- `tools/recomp.py`: the USA `default.xbe` (or the ISO) -> `gen/` through
  xboxrecomp and patches 0001-0057 (0001-0048 as Mad Dash Recomp's; 0049
  NtAllocateVirtualMemory hands out whole pages, 0050 NtWriteFile answers
  STATUS_PENDING on an asynchronous handle, 0051 the directory search's
  lock set up once, 0052 the kernel log's path, Orta's 0046; 0053 save
  states, src/hle/savestate.c; 0054-0055 from upstream v0.19.0; 0056
  rcpss/rsqrtss as the Pentium III's approximations, Concept of Love's 0044; 0057
  lost function starts, Loons Recomp's 0051 plus a guard: its plain form
  cut 0x0016E0E0 in two here). `.data`,
  `EFFDATA` and `DOLBY` are left out of the code sweep. Seeds: `tools/gvr_seeds.json`.
- `src/xbe.c`, `tools/recomp.py`: title ID 5345000B, the one known dump
  hash and the section layout (keep the two in step).
- `src/hle/`: the XDK and CRI in place of the Xbox's, at GunValkyrie's
  addresses (XDK 4134, JSRF's build, so Concept of Love's hooks hold;
  `tools/xbe_match.py` against JSRF's XBE gave the addresses, each
  `ret N` checked): `d3d_hle.c` (the draw path, vertex programs, render
  targets, widescreen 2D and HUD Edges), `dsound_hle.c` (29 entry points
  on our mixer; the Xbox's I3DL2 reverb from the image), `input_hle.c`
  (controllers, keyboard, the mouse as the right stick, rumble, the test
  script), `cri_hle.c` (LOCK/UNLOCK keep only the count: their kernel
  calls let a stream handle be destroyed under a vblank pass, a divide by
  zero at a new game; CRI's idle thread yields the guest CPU),
  `d3d_calltrace.c` (`GVR_D3D_TRACE`, made by `tools/gen_d3d_calltrace.py`).
- `src/guest/`: bring-up (`guest.c`), the dispatch (`program.c`, one
  program), diagnostics (`guest_manual.c`, `crash_report.c`), vertex
  programs on the CPU (`vsh.c`), the in-place reboot / exit to dashboard
  (`relaunch.c`), the window calls (`video_hooks.c`), and GunValkyrie's
  own hooks: `widescreen.c` (CMGameGL's projection, frustum and
  GetTransform), `intro_skip.c` (Skip logos), `modern_sticks.c` (Left/Right stick:
  Modern, experimental).
- HUD Edges (`d3d_hle.c`, `hud_squeeze`): each screen-space draw is
  narrowed back to 4:3 and goes to the side its middle is on; batches of
  quads piece by piece; a menu's backdrop, a full-height panel or a
  centred box keeps what follows it in the middle; a fade or a
  translucent dimming is no backdrop; a full-screen draw of a render
  target is the frame. `GVR_HUD_LOG=frame` logs each draw's side.
- Renderer, overlay, mixer: shared with Orta Recomp and Mad Dash Recomp
  (see CLAUDE.md). Here (not yet in the others): fixed-function specular
  highlights (fvf.vert and light_vertex: per light N.H^power where
  N.L > 0, the viewer the eye or camera space's -z), 2D filter Smooth,
  centred 2D draws clipped to the 4:3 picture in widescreen, and 8-bit
  bump maps with COLORSIGN read offset by 128 (Yggdrasill's walls), and
  Cutscenes: Zoom (story events drawn 4:3, shown zoomed: F->zoom43). Here:
  bump mapping reads (du, dv) from blue and green as signed bytes (the
  water); interpolation blends only frames where the
  game set its 3D view up, and no flipbook texture-matrix step (the
  waterfalls).

## Next

1. Bugs from playing further: later stages, bosses, the other character,
   the ending.
2. Modern sticks: turning while running is the game's slower rate
   (75 degrees a second); strafing plays the forward run.
3. Issue 6's larger asks left: a smaller corner HUD, tutorial tips.
   Save states (src/hle/savestate.c) work on Windows in Valley 1; still
   to try in more places (bosses, cutscenes, menus). Loads are refused
   where a worker thread waits elsewhere, handles or vertex programs
   changed. The first boost in a fresh data folder stalls ~0.5 s once
   (its pixel shader and pipeline built); pipelines.bin keeps it after.
4. Compare the picture with the console (xemu or hardware).
5. Steam Deck: Gaming Mode and Steam Input. Release tarballs must be built
   on Ubuntu 22.04 (`tools/package.py` warns past glibc 2.35).
6. Android: on the RP6 with Turnip, 120 fps at 1x and 2x, 104-120 at
   4x, since fixed-function draws go through the vertex pre-pass
   (fvf.vert's compute build; GVR_VOUT_FF=0 / debug.gvrecomp.vout_ff 0
   turns it off). The stock Qualcomm driver is slow and draws the player
   black. GPU profile: setprop debug.gvrecomp.gpu_profile 1 (4: every draw
   cut to one pixel), read at start. Other phones untried. Build in the cloud: SDK in /opt/android-sdk,
   `external/libadrenotools` submodule, `gunvalkyrie.desktopDir` in
   `android/local.properties`. Touch layout `src/android/touch_controls.c`.
7. Mad Dash Recomp's interpolation work after 2026-11-29 (pairing cost on
   big levels, terrain seams) is not brought over: pairing is never slow
   on the owner's PC. Take it if a level shows seams or slow pairing.
8. The attract demo (Valley 1, `reckey01.bin`: presses only) drifts after
   a while: the player walks into walls. Same path every run and with any
   option, so likely x87 precision (doubles for 80-bit, fsin etc.). Try
   the Xbox's precision and compare screenshots (`GVR_SCREENSHOT`).

9. Sound (issue 11): 3D buffers' own SetRolloffFactor (0.1) is honoured;
   the reverb reaches only the 3D sounds, as on the Xbox (facts). Orta
   Recomp shares the dsound code and likely the bug (prompt given to its
   chat). Mad Dash's renderer has the left-out draw count that wrapped
   below 0 and held pictures back here before v0.1.3 (prompt given).
10. Reverb (issue 11): now the Xbox's own. `src/audio/reverb.c` is
   the DSP image's effect 0 written in C, running on the image's own state
   words (read from the image the game downloads) and on DirectSound's own
   conversion (the recompiled 0x00196E2A and 0x001972EB, called from
   SetI3DL2Listener; double length conversion included, so it decays 4x
   longer than asked, as on the Xbox). Matches `tools/dsp_reverb_ir.py`
   within the DSP's 24-bit rounding for both of the game's presets; the
   in-game conversion gives the Unicorn run's words exactly. Its four
   channels go into the 3D bins 6-9. The conversion adds lRoom to both
   levels (we had applied it twice: 12 dB too quiet in missions, so on/off
   sounded the same). `GVR_AUDIO_STATS=1` logs the reverb's in and out.
   The stereo fold is the Xbox encoder DSP's own (checked); Mono added.
   The rest of the effects chain is mixed as measured (`chain()` in
   mixer.c, `tools/dsp_chain.py`): 3D voices default to bins 6-9 as in
   DirectSound, which reach the speakers at half level (front pair into
   C too, all into LFE), and each back speaker takes half its front.
   5.1's LFE is low-passed as the AC-3 encoder does (8th-order elliptic,
   120 Hz; its ROM coefficients unknown, `tools/lfe_filter.py`).
   3D: the game's own full HRTF (XDK 4134: azimuth only, filters at
   0x001981F8, its own distance curve; facts), Orta's mixer path; taps
   in the chip's minifloat format (measured), / 2048 (the format's own;
   Emusyne within 1.1 dB, facts). The chip's 8-point resampler,
   32-sample gain and HRTF glides, attenuation curve and pitch rounding
   (measured); DirectSound's 600 mB default headroom on 2D buffers.
   3D settings wait for the game's commit (facts). Ours, off by default
   and bit-exact then: night mode, 7.1, head size (from Concept of Love's
   toolkit; its Windows spatial sound not ported).
   Shared with Orta, JSRF, Mad Dash.

## Testing

- Cloud: lavapipe (`apt-get install mesa-vulkan-drivers`),
  `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`; `GVR_NO_DRAW=1`,
  `GVR_SCREENSHOT=dir` (`GVR_SCREENSHOT_FROM`/`_EVERY`), `GVR_CAPTURE=frame`,
  `GVR_INPUT_SCRIPT` (`frame:button:frames`, buttons a b x y black white
  lt rt start back up down left right lthumb rthumb, ours special
  qturn, sticks lsl lsr lsu lsd rsl rsr rsu rsd). A new game reaches play
  near frame 3500 with `1500:start:8` plus `:a:8` every 150 frames from 1650 to 3450; walking
  forward (`3600:lsu:240`) brings up the first tutorial text. gdb (`thread
  apply all bt`) on a stuck run names the game functions; hardware
  watchpoints do not work in the cloud VM.
- A picture whose draws lack pipelines waits for them (`pipelines_wait`,
  4 s at most) with the game's clock and sound held as by F1:
  `GVR_PIPE_WAIT=0` is the old way
  (holes), `GVR_SLOW_PIPELINES=370` acts like AMD's Windows driver, an
  empty `--data-dir` starts with no saved pipelines.
- Before pushing C changes, check that they build for Windows:
  `x86_64-w64-mingw32-gcc -fsyntax-only` on the changed files (package
  gcc-mingw-w64-x86-64, the include paths from `build/dev/build.ninja`).
  `windows.h` defines `far`, `near` and other words as macros.
- A patch edited in place (as 0023 was for v0.1.4) fails an existing
  checkout at configure: reset it with `git -C external/xboxrecomp
  checkout -- .` and `clean -fd`. Say so in the test or release steps.
- Windows: build from a Developer PowerShell; `--log run.log`, not
  PowerShell redirection. F12 captures a frame, Ctrl+F11 dumps threads.
  `$env:GVR_REVERB=0` turns the reverb off for a run.
