# Re-addressing the XDK and CRI hooks for GunValkyrie

GunValkyrie is XDK 4134, JSRF's build. Done: `src/hle/d3d_hle.c` and
`src/hle/input_hle.c` (`docs/STATE.md`). To do: DirectSound, CRI. The
hooks still at another game's addresses wait in `src/reference/` (not
compiled, not scanned for overrides):

- `src/reference/maddash/`: Mad Dash Recomp's `d3d_hle.c` (frame clock,
  CreateDevice, Clear, Present, the draw path with its push-buffer
  reader, vertex programs, frame interpolation), `dsound_hle.c`,
  `input_hle.c`, `d3d_calltrace.c` and its game hooks. Newest code,
  Mad Dash's addresses (XDK 3936: Present, no Swap; mix-bin masks).
- `src/reference/orta/`: Orta Recomp's (XDK 4928) `d3d_hle.c`,
  `dsound_hle.c`, `input_hle.c`, `wait_trace.c`, `cri_hle.c`.
- Concept of Love (JSRF, 4134; not copied in): `src/guest/d3d_hle.c`,
  `dsound_hle.c`, `input_hle.c`, `cri_hle.c` at JSRF's addresses, and
  `docs/jsrf-facts.md`. **Same XDK and the same CRI builds as GunValkyrie**:
  its render-state indices, texture states and API signatures hold as
  they are.

## Steps

1. Names for GunValkyrie's library functions, two ways (both read locally,
   output under `build/`, never committed):
   - `tools/xbe_match.py GUNVALKYRIE/default.xbe JSRF/default.xbe --col
     ../conceptoflove`: functions identical in both XBEs. With the same
     XDK and CRI builds, the library sections should match almost
     entirely, which gives every JSRF hook's GunValkyrie address and the
     data addresses its hooks read (`D3D__RenderState` and friends).
   - Cxbx-Reloaded's XbSymbolDatabase CLI on your own `default.xbe`:

     ```
     XbSymbolDatabaseCLI path\to\default.xbe > build\xdk_symbols.txt
     ```

2. For each hook, take Mad Dash's code (the newest) with the numbering
   and signatures of 4134 (JSRF's), and GunValkyrie's address. Check
   its `ret N` and how GunValkyrie's own code passes its arguments.
3. Data addresses: `D3D__RenderState`, `D3D__TextureState`,
   `D3D__pDevice`, the back buffer, `RS_ENCODE`. Find each in the
   matching GunValkyrie function.
4. Move the file to `src/hle/`, rerun `tools/recomp.py`, build.
5. `tools/gen_d3d_calltrace.py --symbols build/xdk_symbols.txt` makes the
   tracing hooks (`src/hle/d3d_calltrace.c`) once `d3d_hle.c` is in.

Order, as for JSRF, Orta and Mad Dash: the frame clock
(BlockUntilVerticalBlank) and Swap, CreateDevice/Clear/draws, textures,
DirectSound, CRI (its lock and server threads; JSRF's `cri_hle.c`),
XInput, vertex programs, pixel shaders, render targets, lighting,
stencil, fog.
