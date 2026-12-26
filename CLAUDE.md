# GunValkyrie Recomp: notes for Claude sessions

Static recompilation of GunValkyrie (Xbox, NTSC-U, Sega/Smilebit, 2002)
on xboxrecomp, SDL3 throughout so the same code later runs on Android. Set
up from Mad Dash Recomp (wootbeer/maddashrecomp, branch
claude/jolly-fermat-x41j47), itself set up from Orta Recomp
(wootbeer/ortarecomp): launcher, game-file picker, F1 menu, renderer,
mixer, crash reports, Android project and the 48 xboxrecomp patches,
renamed. Orta was built on Concept of Love (JSRF, wootbeer/conceptoflove,
branch claude/happy-planck-qtqk1z): read its
`docs/porting-another-title.md` once for the plan and the lessons.

**Start each session by reading `docs/STATE.md` (one page).** Do not read
`gen/` wholesale: generated C is ~2M lines; grep it for one function by
address or name instead.

## Rules

- **Nothing from the game is ever committed**: no XBE, ISO, extracted files,
  generated C, screenshots, captures, listings, symbol lists, match reports
  or hashes beyond the dump hashes in `src/xbe.c`/`tools/recomp.py`. Players
  supply their own game files. Check `git status` before every commit. No
  personal names, paths or emails in anything committed.
- **Never edit generated C.** Fix the lifter (patch in `patches/xboxrecomp/`,
  to send upstream), the inputs to `tools/recomp.py`, or override a function
  in `src/guest/` or `src/hle/`. Regeneration must stay deterministic.
- **xboxrecomp patches must not overlap.** `recomp.py` and CMake decide a
  patch is applied with `git apply --reverse --check`, one patch at a time.
  To change lines an earlier patch added, edit that patch instead.
  There are 57 now: 0001-0048 as Mad Dash Recomp's (0001-0043 from Orta
  Recomp, 0044-0048 found in Mad Dash), 0049-0051 found here, 0052 from
  Orta Recomp (its 0046, the kernel log's path), 0053 here (save states:
  memory snapshots, where each guest thread waits, page protections),
  0054-0055 from upstream v0.19.0 (its PRs 396 and 366: a new thread's
  IRQL byte, read-only opens use the host cache), 0056 from Concept of
  Love (its 0044: rcpss/rsqrtss as the Pentium III's 12-bit
  approximations, not exact), 0057 from Loons
  Recomp (its 0051, with a guard added here: lost function starts, and
  branches back into gap aliases). Upstream v0.19.0 was
  checked against GV in Dec 2026: nothing else there changes GV, and
  most of our patches would need redoing to move to it.
- **Third-party projects** (Cxbx-Reloaded and its XbSymbolDatabase, xemu,
  other ports): facts only, no code. Symbol databases and listings are read
  from a local clone at run time, never committed. Our own GPL code from
  Mad Dash Recomp, Orta Recomp and Concept of Love may be copied.
- Graphics/audio/input are ours, on SDL3 (GPU API, audio, gamepad);
  xboxrecomp is used for the recompiler and the kernel layer only. No
  NV2A/APU emulation.
- Accuracy over speed; keep fixes minimal and explain them in commit messages.
- Keep `docs/STATE.md` to one page: update it at the end of a session and
  move finished detail into `docs/archive/`. Facts about the game go in
  `docs/gunvalkyrie-facts.md`.

## Overriding game functions

`tools/recomp.py` passes every `.c` file under `src/` to the recompiler,
which reads these forms (literally, at the start of a line):

- `void sub_XXXXXXXX(void)` replaces the function for every caller, direct
  calls included. Declare `extern void sub_XXXXXXXX_gen(void);` to keep the
  original callable (wrapping).
- `void sub_XXXXXXXX_enter(void)` runs at the top of the generated function
  (no trailing comment on that line).

After adding or removing one, rerun `tools/recomp.py`. Guest registers are
`g_eax`... and memory is `MEM32(va)` from `gen/recomp_types.h`. Guest ABI:
stdcall, arguments at `g_esp+4+4n`. Name hooks by address; XDK API names in
comments are fine (public API, factual mapping). Put the API name in the
comment just above the function.

## The XDK hooks

GunValkyrie is **XDK 4134 (D3D8 4134 QFE 2, DSOUND/XAPI 4134), the same
build as JSRF**: Concept of Love's render-state numbering, texture-state
layout and XDK facts hold as they are; only addresses move. Smilebit's CRI
middleware is here too, the same library versions as JSRF's (ADXT 7.58,
ADXF 6.21, SJ 6.02, CVFS 2.23, built Jan 18 2002), with no Sofdec.

Every hook in `src/hle/` is at GunValkyrie's addresses. To add one: find
the function's name and address with `tools/xbe_match.py` against JSRF's
XBE (same XDK and CRI build: library functions match byte for byte) or
Cxbx-Reloaded's XbSymbolDatabase CLI run on your own XBE (output under
`build/`, never committed), and check its `ret N` and argument use in
GunValkyrie's own code before replacing it. Mad Dash's and Orta's
originals are at their own addresses: read them from clones of those
repositories, never build them here.

## Layout

- `tools/xbe_info.py`: identify an XBE (title ID, XDK build, sections)
- `tools/xbe_match.py`: functions shared with another XBE (JSRF, Orta)
- `tools/recomp.py`: XBE/ISO -> `gen/` (xboxrecomp pipeline)
- `tools/dsp_image.py`: decrypt and map the DSP effects image (dsstdfx.bin)
- `tools/dsp56k_dis.py`: DSP56300 disassembler for the image and the GP framework
- `tools/dsp56k_sim.py`, `tools/dsp_reverb_ir.py`: offline only, never in the
  game: a DSP56300 interpreter, and the Xbox reverb's impulse response from
  the game's own DSP code and DirectSound conversion (to check ours against);
  `tools/dsp_chain.py` the same way: where the whole effects chain sends
  each mixbin
- `tools/lfe_filter.py`: designs the 5.1 output's LFE low-pass (the Xbox
  AC-3 encoder's filter) and prints its coefficients for the mixer
- `src/`: launcher, game-file picker, XISO reader, XBE identification
- `src/hle/`: Direct3D, input, DirectSound and CRI in place of the Xbox's
- `src/guest/`: bring-up of the recompiled title and GunValkyrie's own hooks;
  `program.c` routes the dispatch; `relaunch.c` handles a launch (the
  dashboard: exit; the game itself: Mad Dash's in-place reboot)
- `src/gfx/`, `src/audio/`: renderer, launcher/menu overlay, mixer
- `tools/package.py`: release zip; `tools/make_icon.py`: the app icon
- `tools/check_menu_text.py`: run after changing menu labels, values or help
- `external/xboxrecomp`, `external/SDL`: pinned submodules

The owner tests on Windows (PowerShell, MSVC).
