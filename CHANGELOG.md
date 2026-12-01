# Changelog

## v0.0.1 (early, not released yet)

The first version. The game plays on Windows from the start through the
first stages.

### Added

- **The launcher and F1 menu** from Orta Recomp and Mad Dash Recomp: pick
  your disc image or game folder, resolution up to 8x, MSAA or FXAA,
  anisotropic filtering, color correction, CRT look, bloom, frame
  interpolation, Lossless Scaling frame generation, 3D sound, master
  volume, an FPS counter, fullscreen, every setting on the command line.
- **Widescreen:** 16:9 and 21:9 with a wider view. The HUD goes out to the
  screen's edges (Display > HUD > Edges) or stays in the middle. Menus,
  the pause screen, the map and the tutorial text stay where they belong.
- **Sound:** music, voices and sound effects, in 3D.
- **Controls:** controllers with vibration (F1 > Gameplay > Vibration sets
  how strong), keyboard and mouse. The mouse aims; left click shoots,
  right click jumps. Every button can be changed in F1 > Controls.
- **Modern controls (experimental):** F1 > Controls > Sticks > Modern. The
  left stick moves and strafes, the right stick turns all the way round.
- **Skip logos:** a press of A, Start or a left click skips the boot logos
  (F1 > Gameplay, on by default).
- Advanced > Shader note: turn off the "Building shaders" note in the
  corner.

### Fixed (compared to the first tries)

- A crash when starting a new game.
- The HUD sliding into place as a stage fades in.
- The water: it now looks like the original, without a big swirling
  reflection.
- Waterfalls falling sideways with frame interpolation on.
- The Rocket Dash: the picture no longer goes back to 4:3 or changes shape
  during a dash.
- The options screen from the title coming apart in widescreen.
- The YES/NO highlight and the pause menu's highlight not lining up with
  their text.
- The hard disk cache on Windows: the game's cache files were left open,
  and the game kept reading from the disc. Now they're written and used
  as on the console.
- A disc copy with `DEFAULT.XBE` in capitals was turned away on Linux.
- A rare crash when a stage starts with frame interpolation on (found in
  Orta Recomp).
