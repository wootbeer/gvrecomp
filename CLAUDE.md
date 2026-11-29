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
  There are 48 now, as Mad Dash Recomp's (0001-0043 from Orta Recomp,
  0044-0048 found in Mad Dash).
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

## Porting the XDK hooks

GunValkyrie is **XDK 4134 (D3D8 4134 QFE 2, DSOUND/XAPI 4134), the same
build as JSRF**: Concept of Love's render-state numbering, texture-state
layout and XDK facts hold as they are; only addresses move. Smilebit's CRI
middleware is here too, the same library versions as JSRF's (ADXT 7.58,
ADXF 6.21, SJ 6.02, CVFS 2.23, built Jan 18 2002), with no Sofdec.

`src/reference/` is not built and not scanned for overrides
(`tools/recomp.py` skips it):
- `src/reference/maddash/`: Mad Dash Recomp's `d3d_hle.c`,
  `dsound_hle.c`, `input_hle.c`, `d3d_calltrace.c` and game hooks, the
  newest form of the code, **at Mad Dash's addresses (XDK 3936)**.
- `src/reference/orta/`: Orta Recomp's originals (XDK 4928), and its
  `cri_hle.c`.
- Concept of Love's `src/guest/*_hle.c` (JSRF, XDK 4134) are the closest in
  numbering; read them from a clone of that repository.

Each file moves to `src/hle/` once every `sub_XXXXXXXX`, `_gen`, `_enter`
and data address in it (`D3D__RenderState`, `D3D__pDevice`, back-buffer
surfaces, texture slots, `RS_ENCODE`) is GunValkyrie's. Before replacing a
function, check its `ret N` and argument use in GunValkyrie's own code.
Sources of names, all read locally: Cxbx-Reloaded's XbSymbolDatabase CLI
run on the player's own XBE (`build/xdk_symbols.txt`, the owner's output;
never committed), `tools/xbe_match.py` against JSRF's XBE (same XDK and
CRI build: library functions should match byte for byte), disassembly.
`docs/hle-port.md` has the steps.

## Layout

- `tools/xbe_info.py`: identify an XBE (title ID, XDK build, sections)
- `tools/xbe_match.py`: functions shared with another XBE (JSRF, Orta)
- `tools/recomp.py`: XBE/ISO -> `gen/` (xboxrecomp pipeline)
- `src/`: launcher, game-file picker, XISO reader, XBE identification
- `src/hle/`: Direct3D, DirectSound, input and CRI in place of the
  Xbox's (empty until the first hooks are re-addressed)
- `src/reference/`: hooks from Mad Dash and Orta, not built (above)
- `src/guest/`: bring-up of the recompiled title and GunValkyrie's own hooks;
  `program.c` routes the dispatch; `relaunch.c` is Mad Dash's in-place
  reboot (XLaunchNewImage), kept in case GunValkyrie relaunches too
- `src/gfx/`, `src/audio/`: renderer, launcher/menu overlay, mixer
- `tools/package.py`: release zip; `tools/make_icon.py`: the app icon
- `tools/check_menu_text.py`: run after changing menu labels, values or help
- `external/xboxrecomp`, `external/SDL`: pinned submodules

The owner tests on Windows (`C:\dev\gvrecomp`, PowerShell).
