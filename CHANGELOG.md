# Changelog

## Next version (not released yet)

### Added

- **Mouse wheel** (GitHub issue 6). Wheel up and wheel down can each be
  set to a button in F1, Controls, such as changing weapons. Each notch
  is one press. Nothing is on the wheel until you set it.

### Fixed

- **Very quick taps are no longer lost.** A key, mouse button or
  controller button pressed and let go within one frame of the game could
  be missed. Now every tap counts, once.
- **Android: a stretched picture with black bars at the sides.** This
  could happen if the system bars went away at just the wrong moment
  while the game was starting. (Seen in another of our ports, not in
  this one.)
- **Less video memory used in long sessions.** The game makes new
  pictures for its effects (such as the boost's heat haze) from level to
  level, and each one kept all of its memory until you quit. At high
  resolution with anti-aliasing that could fill the graphics card. Now
  most of it is given back a few seconds after a picture stops being
  used.

## v0.1.5 (alpha)

### Added

- **Save states** (GitHub issue 6). F5 saves the game right where it is,
  F9 loads it back, F6 and F7 pick one of 10 slots; the keys can be
  changed in F1, Controls, More. States last until you quit (they are
  kept in memory). A state loads in the same part of the game it was
  saved in, such as the same run of a mission; elsewhere it says "Can't
  load here" and changes nothing.
- **Max GVP cheat** (F1, Gameplay, Cheats) (GitHub issue 6). Keeps your
  GVP, the money for new parts in Power Up, at 99,999,999. Off by
  default. Saving the game saves this GVP too.
- **CHD disc images** (GitHub issue 6). Besides `.iso` and `.xiso`, the
  game files can come from a compressed `.chd` image (made with MAME's
  `chdman createdvd` or `createcd`), which takes about half the space.
- **Night mode** (F1, Sound: Off, Low or High). Makes quiet sounds louder
  and loud ones quieter, for playing at low volume. Off by default.
- **7.1 speakers** (F1, Sound, Output). Sounds beside you get their own
  side speakers. Not tried on real 7.1 speakers yet.
- **Head size** (F1, Sound). The Xbox's 3D sound was made for one size of
  head; on headphones, a smaller or larger one may make it easier to
  tell where a sound comes from. Normal is the same as the Xbox.
- **2D filter** (Settings, Display, 2D filter: Sharp or Smooth). The game
  draws its HUD, menus and text sharp, which looks blocky at higher
  resolutions. Smooth blends them instead. Sharp, as the game draws them,
  is the default.
- **Cutscene zoom** (Settings, Display, Cutscenes: Wide or Zoom)
  (Discord). The story's cutscenes, like the opening, are made for a 4:3
  TV with black bars above and below. In widescreen they showed as a thin
  strip across the screen. With Zoom they are shown as on a 4:3 TV but
  made bigger to fill the screen's width, so most of the black bars are
  cut off. Wide, the way they were, is the default.
- **The mouse cursor hides itself** after 2 seconds without moving,
  when mouse aim is off or you gave the mouse back with Escape. Move or
  click to bring it back. (With mouse aim on, it was already hidden in
  play.)

### Changed

- **Sound takes about a quarter less processor time** and sounds exactly
  the same. This helps slower devices and battery life.

### Fixed

- **Walls and objects missing for a moment** (Discord). The first time
  something new came into view, it could be missing until its shader was
  ready, for seconds on some graphics cards. This left holes in places
  like Civilian Base 2. The game now pauses briefly until it is ready, so
  the first time can hitch a little. Shaders are saved for the next time.
- **Widescreen: the title no longer shows beside the loading screen.**
  The loading picture slides shut over the title like two doors, but the
  title stayed in view in the strips at the sides. The strips now go
  black with the doors.
- **Android: fixed a crash when coming back to the app.** Leaving the game
  and returning could close it.
- **Android: the game now pauses while the app is in the background** and
  goes on where it was when you come back. It used to run on out of sight.
- **Less input lag.** A finished picture now goes to the screen right away
  instead of waiting for the next refresh first, which could add up to
  one frame. The game also reads the controller as it is right then,
  not as it was a few milliseconds earlier.
- **3D sounds move together with the camera.** The game sends all its 3D
  sound changes for a frame as one group, as on the Xbox, instead of
  each one taking effect right away.
- **Two missing pieces of the game's code are back.** When we translate the
  game's code, two of its functions were skipped by mistake. We have not
  seen anything in the game go wrong because of it.
- **Math closer to the Xbox's processor.** Two quick math steps (one over
  a number, and one over its square root) now give the Xbox's rough
  answers instead of exact ones, as the game was made with. Other Xbox
  ports found effects that showed late or not at all because of this.
- Fewer stalls on Windows when the game streams music and data from
  disk: files the game only reads now use Windows' file cache.
- A new game thread no longer starts out marked as busy when it was made
  at a busy moment; the game's sound and runtime code read that mark.
- **Shiny surfaces now shine** (Discord). The game turns on specular
  highlights (the bright shine where light glances off a surface) for
  some things, such as the rock platforms in Valley 1, and we never drew
  them. They are drawn now, with the light and material settings the
  game gives, so those rocks get their glossy look back, and the two
  pillars that frame the view in play shine like brass instead of
  looking almost black.
- **Widescreen: nothing from the 4:3 screen spills into the sides any
  more** (Discord). Things the game draws partly off its 4:3 screen, like
  the HUD's pipe on the loading screen, showed whole in the strips beside
  the picture. They are cut at the 4:3 picture's edge now, as on the
  Xbox.
- **Yggdrasill's walls no longer covered in a pixelated haze**
  (Discord). The walls' bumpy, shiny surface reads its bump map, and we
  read that map with the wrong number format, so a bright cyan layer
  with hard outlines covered much of the level. The walls now show
  their stone with its shine.
- **Widescreen: pool reflections as sharp as in 4:3.** Valley 1's pool
  reflection is drawn into a small picture first, and in widescreen that
  picture was squeezed sideways, so it used less of its detail. It is
  drawn as in 4:3 now.

## v0.1.4 (alpha)

### Added

- **Mono sound output** (Settings, Sound, Output), for one speaker. It
  mixes the sound to one channel the same way the Xbox did when set to
  mono.

### Changed

- **3D sound now uses the Xbox's own filters** (Settings, Sound, 3D sound,
  on by default). Before, that setting did nothing here and 3D sounds
  were only panned left and right. Now each enemy, shot and explosion
  goes through the same direction filters the Xbox used, read from the
  game itself, so you can hear where sounds come from, in front or
  behind. On 5.1 they also move between the front and back speakers as
  on the Xbox. How quickly sounds fade with distance now follows the
  game's own sound library too: close sounds stay at full volume a
  little longer.
- **Sounds played at a different pitch are smoother** (most sound effects
  and the music). Changing a sound's pitch now uses the same method as
  the Xbox's sound chip, measured on real consoles, instead of a simpler
  one that dulled the treble a little.
- **Volume changes glide like on the Xbox.** When a sound starts or its
  volume changes, it now fades to the new level over a fraction of a
  millisecond, as the Xbox's sound chip does, instead of jumping, and
  very quiet sounds fade out the way the chip's own volume curve does.
  A sound that starts now plays from its very first sample, as on the
  Xbox; before, the first moment of some sounds (up to 0.7 ms) was cut.
- **Sound levels now match the Xbox's.** The Xbox's sound library plays
  sounds that aren't 3D (the stage menu's music, menu and message sounds)
  6 dB under their set volume unless the game says otherwise; they were
  too loud here before. 3D sounds (shots, enemies, explosions) now use the
  sound chip's own scale. Checked against a recording of an emulator that
  matches the console: the menu music is within 0.1 dB, and shots within
  about 1 dB.
- **The echo (reverb) is now the Xbox's own** (issue 11). It used to be our
  own reverb built from the standard's description. Now it is the reverb the
  Xbox's sound chip ran, rebuilt from the game's own sound files, and it
  sounds the same as the Xbox down to the sample. It rings longer, about
  4 times longer than the game asks for, because the Xbox's sound library
  did that too.
- We checked how the Xbox turns surround sound into stereo: its sound chip
  mixes it the same way we already did, so stereo was already right.
- **Sounds now go to the speakers the way the Xbox sends them.** The
  Xbox's sound chip runs a chain of effects on every sound, and we now do
  the same mixing it does:
  - The front speakers' sound also plays from the back speakers at half
    volume. On stereo, front sounds are a little louder than before.
  - 3D sounds (enemies, explosions) and the echo play partly from the
    center too, so on stereo they are less hard left or right than
    before. On 5.1 the subwoofer gets them as well.
- **5.1: the subwoofer now only gets the deep bass**, below about 120 Hz,
  as on the Xbox. The Xbox's 5.1 always went through its Dolby Digital
  encoder, which filters the subwoofer channel this way; we now use the
  same kind of filter.

### Fixed

- **Sometimes there was no music or sound at the start**, until after the
  title screen. While the game loads at start-up, its sound system could
  wait for its turn for up to about 10 seconds and miss the start. Now
  every part of the game gets its turn at least every 20 ms, as on the
  Xbox.

## v0.1.3 (alpha)

### Added

- **Android (preview, tried on a Retroid Pocket 6):** the app now plays, with on-screen
  touch controls made for GunValkyrie: two sticks (move and aim), FIRE, JUMP,
  BOOST, the weapons, map, timer, special attack and 180 turn. Their size and
  opacity are in Options > Controls > Touch controls.
- Android on Snapdragon: for high frame rates (Frame interp. at 120 Hz, 4x),
  pick a Turnip driver in Options > Advanced > GPU driver. The phone's own
  driver is much slower here.
- Android: the game's busiest threads are kept on the phone's fast cores, so
  it holds 60 fps where it can (from Worms Armageddon Recomp).
- Android: on Mali GPUs (most Samsung Exynos and MediaTek phones), draws no
  longer wait behind shader builds that Mali's driver may never finish (from
  Orta Recomp).

### Changed

- Faster on phones, mostly with Frame interp. on: the level geometry's
  vertices are now worked out once per game frame instead of again for
  every picture shown. On a Retroid Pocket 6 this was most of the
  graphics time in open areas, even at 1x.

### Fixed

- A short hitch, now and then, while the game's first scenes were still
  being prepared for your graphics card: a counter went below zero and
  held the picture back.
- Shots and other sounds in the world are louder, as loud as the game
  meant (issue 11). The game asks for its 3D sounds to fade slowly with
  distance, and we ignored that: your own shots were about 9 dB too
  quiet, sounds further away up to 20 dB. Their echo (the game's reverb)
  was just as much too quiet and is back too.
- Leaving the game at the title screen no longer ends on a black screen
  when you skipped the logos at start (issue 10). The logos that come
  back before the demo now play in full.
- God mode now really stops hits from taking health, so a big hit can't
  kill you either (issue 10). Before, health was refilled after the hit,
  too late when the hit took all of it.

## v0.1.2 (alpha)

### Added

- **Skip logos: Auto** skips the boot logos without a press (F1 > Gameplay
  > Skip logos: Off, On or Auto).
- **Left stick and Right stick** are now separate options (F1 > Controls >
  More), so you can keep the original left stick (side flips still fill
  the meter) with the modern right stick (it turns all the way round).
  Modern left stick still turns with the right stick. With the left stick
  on Original, the right stick's turn takes over from the left stick's
  while you push it, so pushing them opposite ways doesn't cancel out.
- A left click picks things in the game's menus.
- New keyboard defaults with keys for every button: E OK, 1 2 3 weapons and
  grapple, Space jump, F shoot, Left Shift boost (L stick), Left Alt the R
  stick's click, Tab map, Z timer, Enter pause, Backspace Back. Right
  click now boosts (it jumped; Space jumps). If you have played before,
  choose F1 > Controls > Reset to defaults to get them.
- **New keys** (F1 > Controls > More, all rebindable): Special attack
  (both stick clicks at once; R or middle click), 180 turn (Q: turns you
  round), FPS counter (F10) and Fullscreen (F11, as well as Alt+Enter).
  Bind them to a controller button too, except FPS and Fullscreen.
- **Swap L3/R3 with RB/LB** (F1 > Controls > More) moves boost and the R
  stick's click onto the controller's bumpers, and White and Black onto
  the stick clicks. Choose it again to swap back.
- **`--data-dir DIR` (or `--save-dir`) and `--log-dir DIR`:** keep the
  settings, saves and caches, or the logs, in another folder for that run.

### Changed

- F1 > Controls: Left clears only the key (on the keyboard) or only the
  controller button (on a controller); Delete clears the mouse button.
  Before, Left cleared the whole line.

### Fixed

- `xbox_kernel.log` is written next to `gvrecomp.log` (the data folder),
  no longer in the folder the game was started from.
- **Widescreen, Fit: Bars:** loading screens showed leftovers of earlier
  screens in the side bars; they are black now.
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
