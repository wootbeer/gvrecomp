# GunValkyrie: facts

What is known about the game, for the port. Addresses are the USA
default.xbe's (the only one recognised).

## The executable

- Title: GUNVALKYRIE, title ID 5345000B (SE-011, Sega), North America,
  disc 0, version 1. Retail; entry 0x0013BF0A, kernel thunk 0x001B4BA0.
- Built with **XDK 4134, the same build as JSRF** (Concept of Love).
  Libraries: XAPILIB, D3DX8, DSOUND, XBOXKRNL, LIBCMT, LIBCPMT, XGRAPHC
  4134 QFE 1; D3D8 4134 QFE 2.
- Sections (`tools/xbe_info.py`):

  | Section | Address | Notes |
  |---|---|---|
  | .text | 0x00011000 | game code, 1.57 MB, to 0x0018FA10 |
  | D3DX | 0x0018FA20 | D3DX8 |
  | DSOUND | 0x00190080 | DirectSound |
  | MMATRIX | 0x00199D00 | XDK matrix code |
  | D3D | 0x0019AEC0 | Direct3D 8 |
  | XGRPH | 0x001AC720 | XGraphics |
  | XPP | 0x001AD420 | XAPI peripherals (input) |
  | .rdata | 0x001B4BA0 | |
  | .data | 0x00200420 | marked writable+executable, is data |
  | EFFDATA | 0x0028C540 | DSP effects image data, marked executable |
  | DOLBY | 0x0028D980 | the APU's Dolby DSP code, not x86 |
  | $$XTIMAGE | 0x00294720 | title image |

  `.data`, `EFFDATA` and `DOLBY` are left out of the code sweep.

## Middleware

- **CRI ADX** for music and voices, the same library builds as JSRF's
  (Jan 18 2002): ADXT 7.58, ADXF 6.21 (AFS archives), ADXXB 1.16, ADXXTL
  4134, SJ 6.02, CVFS 2.23, SVM 1.06, WXCI 1.17, MFCI 1.02, RNA 3.18
  (RNADS 3.05: ADX output through DirectSound). No Sofdec (no MWSFD): no
  CRI movies.
- Music `bgm01.adx`-`bgm21.adx`, voices `VOICE_*.adx`, sound effects in
  `Media\SOUNDADX.BIN`, DSP image `dsstdfx.bin`.
- Data: `Media\` (the `%sMedia\` prefix; models `.mdb`, textures `.txb`,
  sprites `.spr`, motions `.mtb`, events `.evc`/`.evb`), `GunValData.dat`,
  stage clip files `st1_clip.bin`-`st10_clip.bin`, `d:\data\xbox\`
  (`xbox.bin`, `SaveImage.xbx`), `z:\data` (the cache partition).
- Smilebit's task names in .rdata (`Title.dll`, `Briefing.dll`,
  `Results.dll`, `Challenge.dll`, `SceneScript.dll`, `MGTexList.dll`,
  `DispSetup.dll`): names only; the XBE imports no loader for them.

## Recompiling

- `tools/recomp.py` (xboxrecomp + patches 0001-0048, no seeds yet):
  12,259 functions, 0 failed, about 1.14M lines in 50 files, 21
  unresolved call targets stubbed. The missed-target pass seeded 492,
  then 22 more (2 rejected).
- The sweep misses functions reached only through tables: 2 in XPP
  (0x001ADEB2, 0x001AD5EC, input device setup), seen as `[ICALL] Failed`
  at boot, now in `tools/gvr_seeds.json` (12,258 functions, 20
  unresolved targets stubbed).

## First boot (no XDK hooks, default.xbe and an empty `Media`)

- Starts a system thread (0x0013DD5A), makes `TDATA\5345000b` and
  `UDATA\5345000b` (TitleMeta.xbx, TitleImage.xbx), reads partition 0's
  header, formats the cache partition (Partition5).
- Connects interrupts: vector 1 -> 0x001B34CD (XPP/USB), vector 3 ->
  0x001A3B30 (D3D's GPU interrupt).
- Then the real XDK Direct3D runs (`out dx, al` at 0x001A4AE9, `wbinvd`
  at 0x001A2A4A) and waits on the GPU: the end of the road until the D3D
  hooks are re-addressed. Opens no game file before that.
- The process ignores SIGINT while the guest spins: stop cloud runs with
  `timeout -s KILL`.
