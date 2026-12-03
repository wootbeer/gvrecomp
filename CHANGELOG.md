# Changelog

## Unreleased

### Fixed

- Invert Y, Modern sticks and God mode stopped working after a few
  minutes of play (issue 5).

## v0.1.1 (alpha)

### Added

- **Invert Y:** F1 > Controls > Invert Y swaps up and down for aiming,
  on the right stick and the mouse, in play (menus are left as they are).
  The original game has no such option.
- **Cheats (for testing):** F1 > Gameplay > Cheats. Start mission makes
  New Game start at the mission you pick (1 to 25); God mode makes hits
  take no health.
- **Look spring:** F1 > Controls > Look spring Off keeps the aim where you
  leave it with the right stick, instead of springing back to the middle.

### Fixed

- A rare crash while the game started on Linux and Steam Deck (two
  threads searching a folder at once).
- A crash when the graphics driver could not make a texture (seen during
  the boot logos on an AMD card): the texture is left out and tried again,
  and the log says why the driver refused.
- Menus kept scrolling by themselves after the window lost focus (a
  controller's stick or the mouse's held aim).
- **Widescreen:** some objects (the pillars' bases in stage 3) stood away
  from the rest of the scene, jumping as you shot; and a piece of the ring
  round the portrait sat apart from it when an item's picture showed
  (issue 2).
- **Widescreen:** the gray reticle's side brackets sometimes jumped out
  to the screen's edges.
- **Widescreen:** looking up at the sky sometimes put the HUD back in the
  4:3 layout.

## v0.1.0 (alpha)

The first release. The game plays on Windows from the start through the
first stages; it hasn't been played all the way through yet, so expect
bugs. Please report them (see the README).

### Added

- **Higher resolutions:** 1x to 8x the original 640x480.
- **Widescreen:** 16:9 and 21:9 with a wider view, as well as the original
  4:3. The HUD goes out to the screen's edges (Display > HUD > Edges) or
  stays in the middle; menus, the map and the tutorial text stay where
  they belong. Bars, stretch or zoom to fit any window.
- **Anti-aliasing:** MSAA up to 8x or FXAA, and anisotropic filtering up
  to 16x.
- **Smooth motion:** frame interpolation above 60 fps for high refresh
  rate screens, or Lossless Scaling's frame generation with your own copy
  (experimental). A steady 30 fps option for weak PCs.
- **Picture:** brightness, contrast, gamma and saturation, a CRT look, TV
  softening and bloom.
- **Sound:** 3D sound through HRTF on speakers, headphones or 5.1
  surround, and a master volume.
- **Keyboard and mouse:** the mouse aims, left click shoots, right click
  jumps. Every button can be changed for keyboard, mouse or controller
  (F1 > Controls).
- **Vibration strength** for controllers (F1 > Gameplay).
- **Modern controls (experimental):** F1 > Controls > Sticks > Modern. The
  left stick moves and strafes, the right stick turns all the way round,
  as in newer games.
- **Skip logos:** a press skips the boot logos (on by default).
- **Shader cache:** shaders are built the first time a scene is played
  and saved for next time.
- **Launcher:** pick your disc image or game folder, checked against the
  USA release. Portable by default, every setting on the command line, an
  FPS counter, fullscreen (Alt+Enter), crash and freeze reports in the log.
