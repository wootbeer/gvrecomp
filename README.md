# GunValkyrie Recomp: GunValkyrie (2002 Xbox) Recompiled and Port

You will need the game files from a licensed copy in order to play it.

A native PC and Android port of GunValkyrie, made by statically
recompiling the Xbox game with [xboxrecomp](https://github.com/sp00nznet/xboxrecomp),
with graphics, audio and input of its own on [SDL 3](https://libsdl.org).
Built from the code of [Mad Dash Recomp](https://github.com/wootbeer/maddashrecomp),
[Orta Recomp](https://github.com/wootbeer/ortarecomp) and Concept of Love.

Unofficial, and not affiliated with the rights holders. **No game data is
included.** You need your own copy of the game to play this.

Available for Windows, Linux / Steam Deck and Android (preview).

**Alpha.** The game plays from the start through the first stages, but it
hasn't been played all the way through yet. Expect bugs. If something
looks wrong, try turning Frame interp. off in F1 > Advanced to see if it
goes away, then report it. Linux hasn't been tried on a Steam Deck yet, and
Android has been tried on one device (a Retroid Pocket 6).

## Features

- **Higher resolutions:** render at 1x to 8x the original resolution (8x is
  5120x3840).
- **Widescreen:** the original 4:3, 16:9 or 21:9 ultrawide: a wider view,
  with the HUD out at the screen's edges or kept in the middle. Bars,
  stretch or zoom to fit any window or screen.
- **Anti-aliasing:** MSAA up to 8x, or FXAA; anisotropic texture filtering
  up to 16x.
- **Smooth motion:** frame interpolation above 60 fps for high refresh rate
  displays, or Lossless Scaling's frame generation with your own copy of
  Lossless Scaling (experimental). On a weak PC, a steady 30 fps (Display >
  Frame rate) with the game at full speed.
- **Color correction:** brightness, contrast, gamma and saturation, a CRT
  look, optional TV softening, and bloom (Low or High).
- **Sound like the Xbox's:** the Xbox's own 3D sound filters, read from the
  game, so you can hear where enemies and shots are, in front or behind;
  the Xbox's own echo (reverb), rebuilt from the game's sound files; and
  sound levels, pitch changes and fades that match the Xbox's sound chip.
  Stereo speakers, headphones, 5.1 surround (the subwoofer gets only the
  deep bass, as on the Xbox) or mono, and a master volume.
- **Controls:** controllers with vibration (and its strength), keyboard
  and mouse (the mouse aims; left click shoots, right click boosts), every
  button rebindable for keyboard, mouse (side buttons and the wheel too)
  and controller, inverted aiming
  (Invert Y), and the aim can stay where you leave it instead of springing
  back (Look spring). Extra buttons for the special attack and a 180 turn,
  and an option to put boost on the bumpers.
  Optional modern controls (experimental), for each stick: the left stick
  moves and strafes, the right stick turns all the way round. Touch
  controls on Android.
- **Android:** the same game and options as PC, with touch controls made
  for GunValkyrie. Supports custom GPU drivers (like Turnip on Snapdragon).
- **Shader cache:** shaders are built while you play the first time and
  saved for next time.
- **Extras:** skip the boot logos (with a press, or always) or the
  launcher, an FPS counter, fullscreen (Alt+Enter), portable by default,
  and every setting on the command line.
- **Save states:** F5 saves the game as it is, F9 loads it back, F6 and
  F7 pick one of 10 slots (see below).
- **Cheats** (see below): start a new game at any mission, god mode and
  max GVP.
- **Easy setup:** point the launcher at your disc image or game folder.
  No runtimes to install.
- **Crash and freeze reports** written to a log, to attach to bug reports.

## Game Files

You need GunValkyrie (USA), either:

- a disc image (`.iso`, `.xiso`, or a compressed `.chd` made with
  `chdman createdvd` or `createcd`), or
- a folder with the extracted game (`default.xbe`, the `data` folder and
  the rest of the disc).

default.xbe SHA-256:
b76dd45396a791d1d76c12cc557557dc83c130f487bc678cc9352d1f05ed0ef0

On first launch, choose Game files in the launcher and pick your disc image
or folder. A disc image is copied into the app's data folder.

Settings, saves and game files are kept in the app's own folder (a
`portable.txt` there marks it). Delete `portable.txt` to use your user
folder instead.

## Playing

- F1, or Back + Start on a controller: the options menu (resolution,
  anti-aliasing, aspect ratio, picture, sound, controls and more).
- Alt+Enter: fullscreen.
- Controller: as on the Xbox. Right trigger shoots, left trigger jumps.
- Keyboard and mouse: WASD moves, the mouse aims, left click shoots (and
  picks in menus), right click or Left Shift boosts, Space jumps, F
  shoots, 1 2 3 weapons and grapple, R or middle click the special
  attack, Q turns round, Tab map, F10 the FPS counter, F11 fullscreen,
  F5 and F9 save and load a state, F6 and F7 the state's slot.
  With Left stick: Modern, A and D strafe and J and L turn. See
  F1 > Controls (and its More page) for the rest, and to change any of
  them.
- Controller: F1 > Controls > More > Swap L3/R3 with RB/LB puts boost and
  the R stick's click on the bumpers.
- **Left stick / Right stick (experimental):** F1 > Controls > More.
  Original is the game's own controls: the left stick walks and turns, the
  right stick aims within a small range. Modern right stick: it turns all the way round
  and aims up and down. Modern left stick: it moves and strafes (and turns
  with the right stick, so it brings the modern right stick with it).
  Strafing uses the running-forward animation, can't side flip, and turning
  while running is slower than standing still, as in the original.
- Command line: `--boot` starts the game without the launcher, and any
  setting can be given for that run, e.g.
  `GunValkyrieRecomp --boot --scale 4 --msaa 4 --aspect 16:9`.
  `--import-iso FILE` imports a disc image without the launcher. `--help`
  lists them all.
- Needs a 64-bit PC with a Vulkan graphics driver: Windows 10/11, or
  Linux / Steam Deck; or Android 11+ (preview, below). No Visual C++
  runtime needed on Windows. Linux needs glibc 2.35 or newer (Steam Deck,
  Ubuntu 22.04 and newer are fine).

## Options and Cheats

Press F1 (or Back + Start on a controller) for the options menu:

- **Display:** resolution, anti-aliasing, texture filter, aspect ratio,
  HUD (Edges or Centered in widescreen), Cutscenes (Wide or Zoom in
  widescreen), fit to window, 2D filter (Sharp or Smooth HUD and text),
  TV softening,
  fullscreen and VSync (PC), frame rate (60 or 30), bloom, and Picture (CRT look,
  brightness, contrast, gamma, saturation).
- **Sound:** master volume; Output: Stereo, Mono, Headphones, 5.1 or 7.1;
  Night mode; Head size (of the 3D sound); 3D
  sound: the Xbox's own 3D filters (On, the default) or a plain pan.
- **Gameplay:** vibration strength, Skip logos (Off, On: a press skips
  them, Auto: always skipped), Skip launcher, and Cheats.
- **Controls:** every button, and on its More page the special attack,
  180 turn, swapping L3/R3 with RB/LB, the sticks (Original or Modern),
  Invert Y, Look spring and the mouse.
- **Advanced:** frame generation, how the game's graphics are drawn, the
  FPS counter, the "Building shaders" note, and the GPU driver on Android.

**Cheats** (F1 > Gameplay > Cheats), all off by default:

- **Start mission:** New Game starts at the mission you pick, 1 to 25,
  with its briefing, so you can play a later mission without playing up
  to it.
- **God mode:** hits take no health, so nothing can kill you.
- **Max GVP:** your GVP (the money for new parts) stays at 99,999,999, so
  you can buy anything in Power Up. Saving the game saves this GVP too.

**Save states** (keys in F1 > Controls > More): F5 saves the game right
where it is into the current slot, F9 loads it back, F6 and F7 change the
slot (1 to 10). A message in the corner says what happened.

- States are kept in memory while the game runs, about 100 MB each. They
  are gone when you quit. To keep your progress, use the game's own Save.
- A state loads in the same part of the game you saved it in, for example
  the same run of a mission. If loading isn't safe there, nothing happens
  and the message says "Can't load here". If it says "busy, try again",
  press the key again a moment later.

## Android (preview)

- Install the APK from the release. Needs Android 11+ (64-bit) with Vulkan.
- Choose Game files in the launcher and pick your disc image. It gets
  copied into the app, so you can delete the image after.
- Controller or touch controls. Back + Start or Android's Back button opens
  the menu.
- Touch controls: the left stick moves, the right stick aims, with FIRE,
  JUMP, BOOST, the weapons, map, timer, special attack and 180 turn on
  screen. They hide while a controller is connected (or set them to Always
  or Off), with their size and opacity, in Options > Controls > Touch
  controls.
- Snapdragon devices: use Turnip. Download a Turnip zip and pick it in
  Options > Advanced > GPU driver. If it crashes, the app goes back to the
  normal driver. On a Retroid Pocket 6 with Turnip: 120 fps with Frame
  interp. at 1x and 2x, about 104-120 at 4x. The phone's own Qualcomm
  driver is much slower and draws the player black.
- To report an issue: long-press the app icon > Share log.
- Lossless Scaling's frame generation is PC only.

## Frame Generation

Options (F1) > Advanced > Frame gen.:  
**Interp.** blends the game's own frames (ours).  
**LS 2x/3x/4x** uses Lossless Scaling's frame generation (LSFG 3.1) to show
two to four pictures per game frame, 120 to 240 fps from the game's 60, so
it wants a screen that fast. It needs your own copy of
[Lossless Scaling](https://store.steampowered.com/app/993090/Lossless_Scaling/)'s
`Lossless.dll`: found in Steam's default library folder, in
`lossless_scaling` next to the settings, or chosen with the Lossless.dll
line. **LS mode** Performance is lighter on the GPU and rougher in fast
motion. Turning Lossless Scaling on or off takes effect at the next start;
it adds about one game frame of delay. Experimental. Nothing from Lossless
Scaling is in this repository or a release.

## Steam Deck / Linux

Not tried on a Steam Deck yet. It should work the same way as Orta Recomp:

- Extract the `linux-x86_64` download and run `GunValkyrieRecomp`.
- Set up the game files once in Desktop Mode (the file picker needs it), or
  put your disc image next to the executable before the first launch and it
  is imported automatically.
- Then add `GunValkyrieRecomp` to Steam as a non-Steam game to play in
  Gaming Mode; the launcher and the F1 menu work with the Deck's controls
  (View + Menu opens the menu in game).

## Reporting Issues

Every run writes `gvrecomp.log` to the data folder (the app's folder when
portable, the default; otherwise
`%APPDATA%\GunValkyrieRecomp\GunValkyrieRecomp` on Windows,
`~/.local/share/GunValkyrieRecomp/GunValkyrieRecomp` on Linux and Steam
Deck); the run before is kept as `gvrecomp-previous.log`. `xbox_kernel.log`
is written next to it. `--data-dir DIR` and `--log-dir DIR` put the data
and the logs somewhere else for that run. After a crash or
a freeze, attach that log (the previous one if you have started the game
again) to your report in the GitHub Issues section, with what you were
doing.

## Building

See [BUILDING.md](BUILDING.md).

## Issues and Limitations

Known:
- Alpha: played on Windows through the first stages only. Linux builds but
  hasn't been tried on a Steam Deck. Android has been tried on one device
  (Retroid Pocket 6).
- The first time you play a scene it can be slow for a few seconds while
  shaders build ("Building shaders" shows in the corner). After that
  they're saved. New versions rebuild them once.
- Modern stick controls are experimental (see Playing).
- USA version only.

Else:
- Please see the "Issues" section in GitHub.

## Credits

- [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) by sp00nz and
  contributors: the recompiler and the Xbox kernel layer this port runs on
- [SDL](https://libsdl.org): windowing, graphics, audio and input
- [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk) (MIT) and
  [DXVK](https://github.com/doitsujin/dxvk)'s shader compiler (zlib), through
  `lib/lsfg` from BattleTanx: Global Assault Recompiled: Lossless Scaling
  frame generation
- [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) (MIT), for
  building that
- [libadrenotools](https://github.com/bylaws/libadrenotools) (BSD-2-Clause):
  custom GPU drivers on Android
- [glslang](https://github.com/KhronosGroup/glslang) (BSD and others, see
  its license): the game's vertex programs made into GPU shaders of their own
- [libchdr](https://github.com/rtissera/libchdr) (BSD-3-Clause, with
  LZMA SDK, miniz, Zstandard and dr_flac): CHD disc images
- Mad Dash Recomp, Orta Recomp and Concept of Love: the code this port
  started from

## License

The project's own code is GPL-3.0; see [COPYING](COPYING). Third-party
licenses are in [licenses/](licenses). The game itself remains the property
of its rights holders.
