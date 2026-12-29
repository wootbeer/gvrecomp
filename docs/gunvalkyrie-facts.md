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
- It never boots itself again. XLaunchNewImage (0x0013ADEC) has two
  callers: XAPI's own return to the dashboard (0x0013E59D) and the game's
  exit (0x000652A0), whose path is the pointer at 0x0024C32C plus 12, or
  none (the dashboard) when that is 0. Nothing sets it but a 0 at start-up
  (0x00065336). So Loons Recomp's later fix to patch 0047 (a warm reboot
  that hangs on a lock a thread of the old boot took) is not needed here.
- Music `bgm01.adx`-`bgm21.adx`, voices `VOICE_*.adx`, sound effects in
  `Media\SOUNDADX.BIN`, DSP image `dsstdfx.bin`.
- 3D sound: the listener is the camera (0x0010CB30 sends the LookAt eye
  from its object's +0x7A8 to IDirectSound_SetPosition every frame; 0,0,0
  on the menus). Each 3D buffer gets SetRolloffFactor 0.1 (its own, not
  the listener's); the player's shots are about 4 units from the camera.
  It sets the listener's and each 3D buffer's velocity every frame, always
  0, 0, 0 (8,838 and 639 calls in a run to a mission), so the Doppler
  term is always 0; it links no SetMin/MaxDistance, SetMode, cone or
  distance/Doppler factor functions.
- All its 3D settings are DS3D_DEFERRED (apply 1). DirectSound writes them
  down and works them out in CommitDeferredSettings (0x00190C3C), called at
  the end of the sound update (0x0010CCBB) and, when asked, after one
  sound's (0x0010DC68). Not deferred, a listener setting commits everything
  (0x001914AC) and a buffer's only itself (0x00190E6A). Starting a stopped
  3D buffer works out its own (0x001947FB, 0x0019482C). DirectSoundDoWork
  does not (0x00192F4D: finished packets only).
- Music level, power of the stereo mix over 10 ms up / 400 ms down: about
  -21 dBFS in the menus, -25 in missions (night mode's middle: -24).
- 3D algorithm: DirectSoundUseFullHRTF (0x001901F6, at sound start-up)
  installs XDK 4134's full HRTF functions (CHRTFSource_SetFullHRTF5Channel
  0x00190127 fills the table at 0x001994D8): position less the listener's
  (0x001920AA; head-relative as it is, but still on the listener's axes);
  azimuth (0x001920F6) from the distances ahead f and right x, 45|x|/|f|
  when |f| > |x| else 90 - 45|f|/|x|, 180 less it behind, negative left
  (no elevation: it is set 0); distance volume (0x001921C7, rolloff the
  listener's times the buffer's): 0 within min, between min and max
  -2000 log10 (d / min x rolloff) (0 while under 1), from max on
  -2000 log10 ((max / min - 1) rolloff + 1); 5.1 only (listener byte
  +0x10), the back pair's power share |az| / 90 - 0.5 held to 0..1,
  towards 0.5 by half the distance under half a unit (0x0019223C, 1000
  log10 of each share; else front 0, back -10000); Doppler (0x001922FB,
  342 units/s). The filter pair (0x00192399): |az| + 1.5 truncated, down
  to a multiple of 3, on 5.1 folded to the front above 90; 61 pairs of
  32-byte entries at 0x001981F8, 180 degrees first; 31 taps (minifloats, below)
  and, in the first entry (the far ear, by the azimuth's sign), the delay
  in samples at byte 31 (Orta's layout, without its elevation index). From those, the per-bin volumes (0x001938E5, unless the mode is
  disabled): with dist the distance term plus the next one (its function,
  0x00192239, is empty here), the 3D front bins 6-7 get the front share + the I3DL2 direct
  level + dist, the back bins 8-9 the back share + direct + dist, the I3DL2
  bin 10 the room level + dist, any other bin dist; each such sum held to
  at most 0, added to the bin's volume and the buffer's volume less its
  headroom, then (mB * 64) / 100 into the 1/64 dB register, at most 0xFFF.
  DirectSound (0x00193DFD) writes the pair's bytes to the APU unchanged
  (methods 0x400-0x438 two taps per ear each, 0x43C tap 30 and the delay
  as fixed point with 9 fraction bits, negated for the other side), so the
  bytes are the chip's own format: a minifloat, sign, 3 bits of exponent
  and 4 of mantissa, m or (16 + m) << (e - 1) in 2048ths, measured on
  retail hardware (Ryzee119's xbox-apu-hrtf, and the probes behind
  hakuX-lr cited by the Ninja Gaiden Black native port). Read so, the
  table is a head: the near ear louder in every band, 2-4 dB more below
  500 Hz and up to 25 dB above 8 kHz at 90 degrees, the treble falling
  behind (8-20 kHz 15 dB lower at 180 than ahead). Read as plain sign and
  magnitude the near ear had less bass than the far one. Level / 2048,
  the format's own: the 3D bins reach the speakers at half level here
  (dsp_chain.py: bin 6 -> FL 0.5, C 0.5, LFE 0.5, BL 0.25) and nothing else
  scales them. Against Emusyne (an emulator the issue 11 reporter found
  matches console footage of Valley 1), aligned on the stage menu's music
  (ours within 0.1 dB of it once 2D sounds got their default headroom),
  the player's shots at the start of Valley 1 were 4.9 dB over at / 1024
  (50, 200 and 400 ms windows alike; each recording's shots within about
  0.5 dB of each other), the mission's opening about 5 dB: / 2048 is 1.1 dB
  under, inside the 1.7 dB two Emusyne recordings' menu music differs by.
  An earlier fit of / 1024 measured against menu music 5 dB too loud. The
  Ninja Gaiden Black native port first matched a console at / 1024, then
  went back to / 2048: its DSP program's effects 0-3 double the 3D bins,
  which GunValkyrie's does not.
  A later run of ours against the same Emusyne recording: title and menu
  music within 0.1 dB, the loudest shots equal, the mission's 50 ms levels
  within 0.4 dB, its spectrum within about 1.5 dB up to 12 kHz. Above that
  Emusyne has much less, in the music too: the stage menu's music (a 48 kHz
  mono ADPCM sound, which the voice processor plays sample for sample) is
  15-21 dB under ours at 14-18 kHz. Nothing on the measured chip filters
  that voice; Emusyne's audio core (Xemu-Symphony) adds its own processing
  (binaural and reverb models, its own resampler), so we keep the chip's
  path. A console recording of the stage menu would settle it.
  Xemu-Symphony itself (read for facts only) agrees on the minifloat
  / 2048, the resampler and a 120 Hz 8th-order LFE filter (its own design
  from the AC-3 standard, not the ROM's words). Its HRTF glide is a
  one-pole guess (marked FIXME), its attenuation a smooth curve, and its
  output stage skips the GP's own routing: 3D corners straight to the
  speakers at a tuned 0.65, no back copy of the front pair. GunValkyrie's
  image does copy it (dsp_chain.py, rechecked: bin 0 -> FL 1, BL 0.5), so
  2D sounds fold to stereo 2.6 dB higher than there; Emusyne is no
  reference for that or for 3D against 2D.
  Rechecked against the recompiled DirectSound: distance (0x001921C7,
  0x00191F28: -2000 log10, truncated), shares (0x0019223C, 0x00191F57:
  1000 log10, -10000 at 0) and the filter fold (0x00192399) match ours;
  the shares and the fold are both gated on one listener byte (+0x10),
  which our surround setting stands for. A mission run kept at most 11 buffers alive (2
  of them 3D): the chip's 256 voices (64 3D) never run out.
  Every call the game's own code makes into the DSOUND section (30
  targets) is hooked but one: 0x00193203, a deleting destructor reached
  only through an adjustor thunk (0x0014B4D0) on the library's own
  objects, which the game never gets from our hooks.
  A buffer's I3DL2 source levels count only if it is 3D: 0x001938E5 adds
  them inside the 3D terms (as 3936 does, Mad Dash Recomp found). The
  game sets them only on its 3D buffers (639 calls in a run, all 0).
  GunValkyrie links no SetMixBinHeadroom:
  the start-up's 1 on bins 0-30 (0x001934CE calls 0x0019301C per bin)
  stays. The table holds no other filter (0x00199348 is the
  straight-ahead pair again, for one mode).
- The voice processor's resampler (measured, same sources; xemu pull
  request 3105): eight points, frames -3..+4 around a 16.16 cursor,
  Lagrange weights for 256 steps of the fraction rounded to 1/65536,
  blended between steps. Each route's gain glides over the 32-sample
  frame from the last frame's to the new one (from 0 for a voice that
  starts: the chip works a frame at a time, so a voice turned on joins at
  the next frame, from its first sample); DirectSound writes a route's level as min(floor(-mB * 64 /
  100), 0xFFF), and the chip's curve is straight lines between whole
  decibels through round(4095 * 10^(-k / 20)) in 1/16384, from 48 dB a
  line to silence at 63 dB. All three are in mixer.c.
- A voice's pitch: XAudioCalculatePitch (0x00190215 -> 0x001935C1) is
  round(4096 * log2(hz * (1 / 48000.0f))), and the chip steps a 16.16
  cursor by 2^(pitch / 4096): ours rounds the rate the same way. The
  HRTF taps and delay glide over the 32-sample frame like the gains.
- A buffer's default headroom (0x00191671, from the set-up 0x00191999):
  0 with flags 0x10 (3D) or 0x82000, else 600 mB, taken off the volume.
  The game sets 0 after making each of its stereo streams (flags
  0x400a0), so only its 79 mono 2D sounds keep the 600 (6 dB down).
- The per-voice I3DL2 filter (0x00193EFA mode 3, coefficients from
  0x00196F43) is a first-order low-pass from the HF levels and is off
  when they are 0: in GunValkyrie the mission's room HF and every
  SetI3DL2Source are 0, so no voice is filtered.
- Reverb: SetI3DL2Listener twice, at the title (room -1000, room HF -6000,
  decay 0.17 s: next to none) and at the mission (room -1200, decay 1.65 s,
  reflections -1363, reverb -1153). Only the 3D sounds (shots, enemies,
  ambience) reach it: their buffers give no mixbins, so DirectSound's 3D
  default applies (table 0x0019923C: XTLK 6, 8, 7, 9 and I3DL2 10, all at
  0); I3DL2 source room 0. Music, voices, the ADX sound effects (three
  stereo streams) and the 2D buffers (mixbins 0, 1) have none, as on the
  Xbox. The reverb send takes the distance gain, so the rolloff bug made
  the echo as quiet as the shots.
- The DSP effects image (`Media\dsstdfx.bin`, `tools/dsp_image.py`):
  scrambled, unscrambled by DirectSound while downloading it (0x001924C9:
  a 64-bit shift register 0x00195E9F, key 0x00195F18, cipher 0x00195F45).
  20 effects, run in order each 32-sample frame. GP X memory 0xC00-0xFFF
  is the mixbuffer again (X 0x1400-0x17FF), so an effect's "X 0xC00 +
  0x20n" is mixbin n. 0: an I3DL2 reverb (1211 words, 380 KB of scratch
  for its delay lines) on bin 10, adding four channels into bins 6-9 (the
  crosstalk bins) at unity. 1: crosstalk, bins 6-9 through an 11-sample
  feedback filter (gain about -46 dB as loaded, so close to a pass-through)
  into temps. 2-5: each temp into its own speaker bin (0, 1, 4, 5) at 0.5,
  and through 6-9 into centre and LFE. So 3D voices (dry, bins 6-9) and the
  reverb both reach the speakers at -6 dB, as loaded; whether the library
  changes these gains per speaker set-up is not checked. 10-15: effects on
  FX sends 12-23 (unused by the game's buffers). 16: the same reverb on
  bin 11 (FX send 0) straight into bins 0, 1, 4, 5. 17: a peak meter on
  bins 0-5. 18-19: front left and right added to the backs. The reverb
  (effect 0; written in C in src/audio/reverb.c): the send halved, a
  one-pole filter, then every other sample, so it runs at 24 kHz, 16
  samples a frame, and its output is each sample twice (no filters either
  way). 14 delay lines, circular DMA buffers in scratch memory (4 bytes a
  sample; the state's sizes and tap lengths are in bytes): A, the input,
  6000 samples, 15 taps (0-4 reflections, 5-12 into the late network in
  signed pairs, 13-14 into the chain); B, C, D, 6000 each, a chain (A's
  tap 14 into B, B's second tap into C, C's into D, each through a
  one-pole filter), whose 8 taps are summed in two halves; E-H (680-720),
  feedback combs (gains -0.4, 0.4, -0.4, -0.4) on reflection taps 1-4,
  tap 0 added to each; I-L (1392-2476, the delay is the whole line), a
  4x4 network through I - J/2, fed by A's taps 5-12 and a fifth of the
  chain's sum, a one-pole filter per line; M, N (24000), a loop on
  itself and the chain's halves (x0 as loaded). Each corner: 128 x
  (comb x gain + network line x gain + M or N x half that gain); state
  words 0x46-0x87 hold what DirectSound writes. A change moves the chain's
  and network's taps at once and the others one at a time (each faded out
  over 128 samples, moved, faded in: 17 frames), and eases the six output
  gains (x0.971 a frame).
- SetI3DL2Listener (0x0019153D) only stores the 12 fields; the commit
  (0x00190C3C -> 0x00192D94) reads the reverb's state words 0-69 from the
  DSP, converts (0x001972EB with helpers 0x00196BDD-0x00197601, x87) and
  writes back words 70-135 and the flags word (bit 2: new settings). It
  adds lRoom to lReflections and to lReverb before turning each into a
  gain (0x00196BDD), so the room level is in the reverb's own gains; it
  never reads flRoomRolloffFactor.
  The delay lengths are turned from bytes into samples by 0x00196E2A, and
  0x00192D94 calls it once and then 0x001972EB calls it again, so the
  conversion works with lines a quarter of their real length: tap
  positions come out a quarter as far, and the feedback gains are those of
  lines 4x shorter. The reverb so decays 4x longer than asked. Measured on
  effect 0's own code with GunValkyrie's play setting (decay 1.65 s): T20
  6.6 s as the game runs it, 1.4-1.5 s with one conversion; energy about
  -12 dB under the send, onset 8 ms (the reflections delay). Real hardware
  and emulators that run the game's DirectSound do the same.
- DirectSound's GP framework (0x5CC bytes of DSP code at 0x001994F8, copied
  by 0x00192432): each frame it reads the host's 6 command words, loads
  the image's code to P 0x171 and its states to X 0x80 on request, calls
  the effects at P 0x171, then DMAs mixbins 0-5 (in AC-3 order L C R Ls
  Rs LFE) to circular buffers in the scratch memory. DSP DMA facts (xemu):
  DSP address < 0x1800 is X, 0x1800-0x1FFF Y, 0x2800-0x37FF P; buffer 0-3
  the GP output FIFOs, 0xE circular scratch, 0xF scratch.
  `tools/dsp56k_dis.py` disassembles both.
- Speaker set-up: DirectSound's constructor (0x00191290 area) stores the
  speaker config at +8: the title's override (0x001994A0) if it set one,
  else XAPI's XGetAudioFlags (0x0013AC35: the dashboard's audio setting,
  setting 9, checked against the AV cable at the kernel's AvPack). Low word
  0 stereo, 1 mono, 2 surround; 0x10000 Dolby Digital, 0x20000 DTS. The
  APU set-up (0x00193504) raises a flag (byte +0x68) for surround or
  Dolby Digital that nothing in DirectSound reads. The setting acts only
  on the encoder (EP) set-up: Dolby Digital sets it up for AC-3
  (0x00196410); stereo or mono writes a channel count, 2 or 1, into its
  parameters (0x0019633A-0x0019636A), so the fold of the speaker bins to
  stereo is the EP's work.
- The effects image's chain (tools/dsp_chain.py): the GP framework calls
  P 0x171 and all 20 effects run every frame, each falling into the next.
  DirectSound writes only effect 0's state (the I3DL2 commit, 0x00192D94,
  is the only caller of its effect-state writer 0x001927CF); the game
  names effect 0 the reverb and effect 1 the crosstalk (DSEFFECTIMAGELOC
  {0, 1}, stored at 0x00190260) and links no SetEffectData. So effects
  1-19 run on the image's own settings, measured as a mixing matrix:
  FL -> FL + 0.5 BL and FR -> FR + 0.5 BR (effects 18, 19: BL += 0.5 FL,
  BR += 0.5 FR, last of all); C, LFE, BL, BR as they are; 3D FL (bin 6)
  -> 0.5 FL, 0.5 C, 0.5 LFE (and 0.25 BL by 18), 3D FR likewise; 3D BL
  (8) -> 0.5 BL, 0.5 LFE, 3D BR likewise. Effect 1 (crosstalk) adds only
  a -74 dB tail. The FX sends (11-23) feed effects 10-16 (filters, echo,
  a second reverb); nothing the game plays sends to them (the mixer logs
  "mixbin N (effect send)" if one ever does).
- DirectSound's default mixbins (no list given, 0x001903DA): a 3D buffer
  6, 8, 7, 9, 10 (3D FL, BL, FR, BR and the I3DL2 send, 0x0019923C);
  otherwise by channels (0x0019813C): mono and stereo FL, FR; 4: FL FR BL
  BR; 6: all six.
  SetMixBinVolumes keeps a volume per mixbin number (0x001903B5): it does
  not change which bins a buffer feeds.
  In a run to a mission the game made three kinds of buffer: stereo
  streams (flags 0x400A0) and mono ADPCM sounds (flags 0, mixbins FL FR
  given), both on the front pair, and mono 3D sounds on the 3D default;
  SetMixBinVolumes only ever names the bins a buffer feeds. No 4- or
  6-channel buffers, no effect sends.
  IDirectSoundBuffer_Stop (0x00190B38) cuts a voice at once:
  CMcpxBuffer_Stop (0x00195093) with no flags skips the envelope path and
  0x00194510 writes the APU's VOICE_OFF (0xFE820128), not VOICE_RELEASE.
  The CRI player stops the intro's music stream mid-level when the title
  screen comes up and starts the title music on the same buffer about a
  frame later: a click and ~10 ms of silence, from the game. Recordings
  from an emulator of the APU show the same cut and 512-640 samples of
  silence at that moment.
- The EP's program (0x00197FFF builds its image, plain DSP56300 words):
  a loader at P 0 (0x0028D980), a DMA routine at P 0x180 (0x0028DCA0) and
  six overlays loaded at P 0x300 on demand, the AC-3 encoder's stages
  (0x0028E220, 0x0028ECF0, 0x00290E00, 0x00292748), mono (0x00294298,
  0x7D words) and stereo (0x00294490, 0x8A words); then a parameter block
  (0x002946B8, at X 0xBC0). The loader reads its words 1-3: AC-3 stages
  when 1 and 2 are set (Dolby Digital and surround), else word 3 picks
  mono (1) or stereo (2). Both read the GP's five main outputs (L C R Ls
  Rs; LFE is left out) 256 samples at a time and write two channels:
  stereo L = L + 0.7071 C + 0.7071 Ls, R = R + 0.7071 C + 0.7071 Rs;
  mono, to both, 0.5 L + 0.7071 C + 0.5 R + 0.3536 (Ls + Rs), i.e.
  (L + R) / 2 of the stereo fold. Word 16, if set, scales the
  coefficients by word 17 (0.794, -2 dB); DirectSound leaves it 0. The voices' mixing and the GP effects do not
  change with it. The game never asks for the setting: the DirectSound
  functions its code calls (29, all replaced by our hooks) include no
  GetSpeakerConfig, and only DirectSound's constructor calls
  XGetAudioFlags.
- The AC-3 encoder's LFE: stage 1 (0x0028ECF0) runs it, before the
  transform, through four cascaded direct-form-I biquads (P 0x4BF; 5
  coefficients a section, a1 and b1 halved; with first-order error
  feedback), 256 samples a block, coefficients at Y 0x800, then codes 7
  transform coefficients for it. A flag switches the filter (x:$23E, bit 10
  of the word stage 1 builds at X 0x935 from parameter word 10, which is 1);
  word 9 would switch a 3-biquad band limit on the main channels (Y 0x814 by
  word 8), and is 0. The main channels also go through the transient
  detector's 2-biquad high-pass (Y 0x8A2). These match the AC-3 standard's
  encoder notes (A/52 8.2.1.3, 8.2.2): the LFE "8th order elliptic filter
  with a cutoff frequency of 120 Hz", the transient detector's "cascaded
  biquad direct form I" 8 kHz high-pass. Y 0x800 and above is never loaded
  by the image (the EP's Y RAM is 2K words; the chip's ROM there), so the
  exact ripple and stop band are not in the game.
- Data: `D:\data\xbox\` (seen at boot: `xbox.bin` first, then
  `spr_common.spr`; models `.mdb`, textures `.txb`, sprites `.spr`, motions
  `.mtb`, events `.evc`/`.evb`), `GunValData.dat`, stage clip files
  `st1_clip.bin`-`st10_clip.bin`, `SaveImage.xbx`; `Z:\data\xbox\` on the
  cache partition, where it copies `xbox.bin`. Strings also name
  `%sMedia\` and `Media\SOUNDADX.BIN` (CRI's sound effects).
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

## First boot (no XDK hooks, default.xbe only)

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

## Shared with JSRF (`tools/xbe_match.py`)

- Against JSRF's XBE: 2,472 of 11,686 GunValkyrie functions matched (2,411
  exact): D3D 263/270, DSOUND 335/346, XPP 219/220, MMATRIX 35/43, XGRPH
  10/10, and 1,610 in .text (CRT, CRI ADX, shared Smilebit code). 154 of
  Concept of Love's 206 hooks have a GunValkyrie address; the DirectSound
  ones without one are methods GunValkyrie does not link.
- Data the hooks read, paired through identical functions: `D3D__pDevice`
  0x001AC6F0 (JSRF 0x0019DCE0), `D3D__RenderState` 0x001A97E0,
  `D3D__TextureState` 0x001A95E0, the library's synchronous-mode flag
  0x001A95D0, XAPI's gamepad device type 0x001AD440. The render-state
  encode table (byte-identical to JSRF's 0x001C4248) is at 0x001B52C8;
  SetShaderConstantMode's fixed constants at 0x001A86B8.
- XbSymbolDatabase on the XBE (315 names, `build/xdk_symbols.txt`) agrees
  with every hook address and data address taken from the match, and with
  the 4134 render-state indices (FogEnable 82, PSTextureModes 117,
  StencilEnable 125, CullMode 128). It also names DSOUND's entry points
  for the DirectSound port.
- 4134's device: vblank callback +0x242C, back buffers +0x207C (by
  GetBackBuffer's index), GPU DMA registers through +0x2264 (PUT masked to
  26 bits), enabled lights +0x398.

## Boot with the D3D and input hooks (default.xbe, empty `data`)

- CreateDevice: back buffer 640x480, format 0x11 (LIN_R5G6B5), multisample
  0x11, flags 0x2E, presentation interval 1. Back buffers 0x001ABC9C (data
  0x00084000) and 0x001ABCB4 (0x0011A000). Three frames are presented.
- Opens controller port 1. Before the data reads, the game makes vertex
  buffers (0xC000 and 0xBFA0 bytes), an index buffer and 128 x 128
  textures (`GVR_D3D_TRACE`).
- Then reads `D:\data\xbox\xbox.bin`, copies it to the cache partition,
  and asks for `spr_common.spr` over and over (about 2.5M times in a
  minute without the data), then returns to the dashboard.

## Boot with the front end's data (`data\xbox\` top level, Media's small files)

- Copies its files to the cache partition as it goes (`Z:\data\xbox\`),
  then: the Sega, Smilebit and ADX logos, the intro, the title screen,
  the "Valley 1" loading screen and the attract demo, in a loop; 60 fps
  on lavapipe outside the first loads, no dropped draws, no ICALL
  failures (without DirectSound and CRI hooks: no sound yet).
- Fog and pre-transformed vertices: for XYZRHW the XDK runs a pass-through
  program of its own (SetVertexShader -> 0x001A0150, execution mode 6, the
  privileged program range), picked by the fog table mode: NONE ->
  0x001A8858 (oFog = specular alpha), a table mode -> 0x001A86E8 (oFog =
  1/rhw) or, with the device's flag 2 (+8), 0x001A87A8 (oFog = z). The
  fog setup (0x001A54F0) gives NONE: spec-alpha generation, linear with
  bias 1 and scale 1 (the factor itself). The logos are drawn with linear
  table fog 10-2000 on and specular alpha 0: taken as vertex fog they were
  black, and the demo's full-screen draws flat fog red.

## DirectSound and CRI

- The game calls 29 DirectSound entry points directly, all named by
  XbSymbolDatabase; no DirectSoundStream (CRI's RNADS output uses
  buffers). In JSRF's DSOUND the small IDirectSoundBuffer_* wrappers look
  alike: by fingerprint alone JSRF's SetMaxDistance paired with
  GunValkyrie's SetRolloffFactor (0x00191262) and SetPosition with
  SetVelocity (0x0019122D); the names decide.
- CRI's data, laid out as JSRF's: lock count 0x00270694, idle count
  0x0027069C, server passes 0x002706A0, decoder passes 0x002706A4, idle
  stop flag 0x002706B4; the vblank servers' callbacks 0x00270D78/0x00270D80.
  CRI's threads: the idle spin 0x00140200, the vblank server 0x00140240
  (BlockUntilVerticalBlank, then a pass).
- Once DirectSound worked, CRI started and its idle spin (no kernel call)
  held the guest CPU: the game stopped at frame 3. Without DirectSound,
  CRI never got that far and the game ran silently.
- CRI's LOCK (0x00140120) makes three kernel calls (thread priority get
  and set, resume the idle thread) before raising its count; UNLOCK
  (0x00140160) suspends the idle thread and restores the priority. Under
  the guest CPU lock each call let another thread run: a vblank pass over
  the 16 stream outputs (0x002808A0, 0xA4 each, byte 0 = in use;
  0x00144A90 -> 0x00144910 -> 0x00144040) stopped at its LOCK, the game
  thread destroyed the handle (0x00144CB0 zeroes it) and the pass divided
  by its buffer size, +0x28 (0x00144113). The outputs sit on CRI's
  DirectSound layer (interface 0x0022A828, buffer object vtable
  0x0022A840; buffer size read through IDirectSoundBuffer_Lock).
- At start-up the sound thread (the second, XAPI start 0x0013DD5A, ctx
  0x0010CFA0) opens Media\dsstdfx.bin while the game thread loads the
  front end's sprites. Under the guest CPU lock the game thread took the
  CPU back after each kernel call (a critical section is not fair), and in
  one run the sound thread waited about 10 s: DirectSound came up after
  the title's opening and its music never played. Patch 0023 now gives a
  thread that has held the CPU for 20 ms while another waits a turn to
  that one first.
- Its sound banks are `Media\SOUNDADX.BIN` (ADX) and `Media\SOUNDWAV.BIN`;
  without them it creates no buffers and runs silently.

## Memory protection

- The game toggles its own resource memory read-only (0x2) and back
  (0x4) through XAPI's VirtualProtect (0x0017AD6C, from 0x0015C460-
  0x0015FF40): about 20,000 NtProtectVirtualMemory calls in a few minutes,
  the first on 192 KB at 0x01091000.
- With NtAllocateVirtualMemory blocks not rounded to whole pages, the
  heap's next block shared the last page of such a region; on Windows the
  heap then faulted zeroing a DirectSound buffer it handed out there
  (guest 0x0164D300, page offset 0x300). Patch 0049 rounds to pages.
- Save states (patch 0053) keep these protections per page and put them
  back: in Valley 1 about 1.2 MB from 0x01091000 is read-only at a time,
  and blocks are freed and handed out again while protected (patch 0008
  makes a freed block read-write), so the map is cleared on a free.

## Save states (src/hle/savestate.c, tests in Valley 1)

- A state is about 102 MB: 64 MB of RAM plus 38 MB of the contiguous
  window in use (the D3D push buffer and textures' memory among it).
- At Swap the game thread's stack holds 9 return addresses from Swap up,
  the same in the hub menu and in a mission (one loop dispatches both);
  4 other guest threads wait (CRI's server, decoder and idle threads and
  one more), each at the same kernel call between passes. A load right
  after the save point was once refused because one of them was mid-pass
  ("busy"); the next try loaded.
- Saved at frame 5200, walked about 130 units, loaded at 5600: the player
  is back at the saved position to the hundredth, and turns and fires
  after; CRI's passes go on at 120 a second. A state saved in the hub
  menu is refused in a mission (the vertex programs differ).

## Widescreen (Smilebit's CMGameGL, as JSRF's)

- The projection setter 0x00154740 (JSRF 0x00153EC0) builds every
  perspective from a matrix at 0x0022ACD0 (x scale m00 constant 1.0) and
  copies it to 0x00271298 for the vertex programs. The frustum setup
  0x00154310 (JSRF 0x00153A90) keeps the horizontal side planes at
  0x00271220..2C from tan(fov/2) at this+0x54. CMGameGL's viewport is at
  0x00271270 (JSRF's data + 0xC3A0).
- Most 3D is fixed function (SetTransform), some vertex programs. 2D is
  pre-transformed (XYZRHW); the boot logos are full-screen quads (-192 to
  832) with the logo in the middle of a 1024x1024 texture.

- Cutscenes are events: 0x00057870 (thiscall, the event index) loads one
  from the table at 0x00202D30, pairs of directory and file: 0 pre_pu00,
  1 p_up00, 2 pre_pu01, 3 p_up01 (power-ups), 4 Opening\\op.evb, 5-6
  last_boss\\last_00/01, 7-8 Ending\\ending_00/01, 9 end_roll, 10
  evbtest. The event task's update 0x00057930 (ecx = task) runs every
  frame while it plays: state at ecx-16 (0, 1, 2 loading, 3 playing),
  index at ecx-28. The opening plays after New Game (A once at the title
  menu, then nothing: A or Start skips it); it is drawn full screen with
  2D black bars over rows 0-83 and 396-479 (a 640x312 band), and its
  flashbacks are a 4:3-wide picture over a full-screen fade.

## The loading screen

- Its picture is one 1024x1024 DXT1 atlas, drawn after New Game as two
  halves the screen's width (2 quads, 4 while they move) that slide shut
  from above and below in 15 frames, over the title, which the game goes on
  drawing under them until its scene ends; then the picture is the frame's
  first draw. They slide open again over the stage. Blended (source alpha),
  alpha test on. The boot logos are the only other textured pictures as
  wide as the screen (title, demo and missions 1, 4 and 9 looked at).

## The HUD (seen at 16:9 in Valley 1, frame capture)

- The gauges are a handful of pre-transformed 2D draws at the end of the
  frame, each a batch of one gauge's quads from the HUD atlas (A8R8G8B8
  512x512): the left gauge with its blue tube and counter, the bottom
  right one, the red and blue bars as untextured quads, the small pipe at
  the bottom left. HUD Edges places each by its middle (d3d_hle.c).
- The CAUTION sign and the lock-on brackets are 3D, near the camera
  (CMGameGL 0x00156482, world identity, blended, no z write).
- The two dark pillars at the 4:3 edges are a camera-attached 3D frame
  (CMGameGL 0x001568AF: 647 vertices opaque, 441 blended, 15), drawn with
  the same camera setup as the scene, so the wider view leaves them at
  their 4:3 places. Not moved yet.
- One camera object (0x00F85330) is set up about three times a frame from
  0x0015491B and 0x00154960, the same field of view (tan 0.766 in play),
  only the near plane differing. GVR_VIEW_LOG=frame logs 60 setups from
  that frame.
- In the cloud a new game needs Media\SOUNDADX.BIN and SOUNDWAV.BIN: without
  them the sound manager (0x0010CA70) waits for good at the stage load.

## Lighting (frame captures, Valley 1)

- Lit fixed-function draws turn SPECULARENABLE on (state 93; LOCALVIEWER
  94 is 0, NORMALIZENORMALS 123 is 0, the normals are unit length). One
  directional light. The level (FVF 0x2D2, from 0x00156901) takes its
  specular colour from the vertices (SPECULARMATERIALSOURCE 2), power
  20, light specular white: the shine on Valley 1's rock platforms. The
  camera-attached pillars (0x001568AF, FVF 0x112) have material specular
  0.30, 0.28, 0.21 at power 1 and 0.86 at power 10: a broad gold sheen.
  Enemies (0x0015680C) power 100.
- Enemies also add a 32x32 DXT1 ramp in stage 1 (ADD), its coordinates
  generated from the camera-space normal (TEXCOORDINDEX 0x10000) through
  a texture matrix whose two columns are both the light's direction:
  u = v = N.L, so the ramp's corner lights the side facing the light.
- The HUD's atlas draws ask for point filtering (MAG/MIN/MIP 1), address
  CLAMP.

## Boot logos and stage start

- Three logo scenes (base vtable 0x001C5098, update 0x00045720): Sega
  (vtable 0x001C50AC, update 0x00045930), Smilebit (0x001C50B8,
  0x00045960), CRI ADX (0x001C50C4, 0x000459D0, then the title once the
  loader is idle). Each counts its frames at this+0x14 and ends past 0xF0
  (fade in to 60, out from 180); none takes a press. Their pictures are
  texture-name indices 0x94, 0x95 and 0x96-0x98 (`adx640nb/pb/vb`) of
  the name table at 0x00223A28, loaded by 0x00045440.
- The HUD's 2D draws in play (XYZRHW, texture-name atlas 004e0000) are
  indexed triangle strips of quads joined by repeated indices. One batch
  of 12 quads holds the right gauge (x 500-640 of 640), the lock-on
  reticle (brackets at 148-164 and 476-492, centre and bars 251-380) and
  the CAUTION sign (260-380, y 36-68); the left gauge, its tube and its
  red bar are draws of their own.
- The map (White in play) dims the screen with an untextured black quad
  at alpha 0xC0 drawn after the HUD, then draws itself on top. Back does
  nothing in play; Start pauses (no dimming, a centred menu: a box x
  202..438, y 134..346, its text, and the cursor, two draws at 268..372
  around the chosen line; over the dialogue panel when one is up).
- Tutorial and dialogue text: the left gauge turns over into a panel with
  a face and a text box while the screen dims behind it; the panel is HUD.
  It swings in as one batch (texture-name atlas 005e0000) from x 0..278
  to 0..638, then settles at x -112..599, y 260..480; its text is a draw
  of its own (x 182..466), then a 4-vertex arrow at 560..580. Walking
  forward from the start of Valley 1 brings the first one up (frame ~3700
  of the scripted new game, with `3600:lsu:240`).
- A stage starts behind an untextured black full-screen quad: opaque for
  about 20 frames, then its alpha falls by 12 a frame to 0, with the HUD
  drawn under it (frames ~3470-3510 of a scripted new game).

## Water

- Valley 1's pool (frames ~4050-4250 of the scripted new game, the
  intro's waterfall shot): the cliffs are drawn into a 64x64 linear
  render target (draws from 0x001568AF into a 64x64 viewport), then the
  water is one quad (a vertex program, 14 instructions) with texture
  modes PROJECT2D, BUMPENVMAP: stage 0 an R5G6B5 128x128 ripple map, stage
  1 the target in texel coordinates (-45..109). The ripple map holds du in
  blue and dv in green as two's complement bytes around 0, red a
  constant 0x84; the bump matrix is a rotation of magnitude 8 that turns
  each frame.
- The first frame of that shot has no water: the game draws the reflection
  into the 64x64 target but sends the water quad (from 0x001568AF) only
  from the next frame on. Seen with every shader ready, so it is not a
  draw of ours left out; not compared with an Xbox.
- The pool's water quad maps the 64x64 target in texel coordinates the
  game computes from the reflection pass's own projection (-45..109 both
  ways at 4:3). With that projection squeezed for widescreen, u became
  -26..90: the same picture from fewer texels. Views into a viewport
  under 320x240 keep the game's projection (widescreen.c).
- Yggdrasill's walls (mission 9, draws from 0x001568AF, a vertex
  program, blended on top of the wall's first pass): texture modes
  PROJECT2D, BUMPENVMAP, PROJECT2D. Stage 0 a 512x512 X8R8G8B8 bump map,
  stage 1 a 64x64 X8R8G8B8 glint map (CLAMP), stage 2 the wall's colour
  (DXT1 1024x1024); bump matrix 0.6, 0, 0, 0.6; the combiners give
  v0 * (t1 + t2). The bump map holds du in blue and dv in green offset
  by 128 (flat areas 0x80, slopes up to 0xF3, red a constant 0x80), with
  D3DTSS_COLORSIGN (texture state 10) 0xF0000000 on stage 0. Valley 1's
  water ripple map has the same COLORSIGN but is two's complement (see
  above), so we read 8-bit channels offset by 128 and narrower ones as
  two's complement. Read as two's complement, the walls' flat areas
  sampled the glint map's cyan corner: a haze with hard outlines.
- Waterfalls are flipbooks: a 512x512 DXT1 texture of 16 frames side by
  side (32 px each, each frame the one before 8 px further down), the
  stage's texture matrix scaling u by 1/16 and stepping its offset (third
  row) 1/16 every two frames, wrapping.

## Hard disk cache

- The game copies disc files to `\Device\Harddisk0\Partition5\data\xbox\`
  (the host's `saves/Cache/data/xbox/`) on first use: it creates an empty
  `<name>.tmp` marker (write, unshared, synchronous), opens `<name>` for
  writing (unshared, asynchronous, FILE_NO_INTERMEDIATE_BUFFERING:
  options 0x48), later writes it in one NtWriteFile with an event, deletes
  the marker (NtDeleteFile) and closes the file only where a pending write
  completes (a write answered STATUS_SUCCESS left it open for good). A
  load opens `<name>` shared for reading (options 0x60) and copies again
  while a marker is left. At boot the cache reads as empty again (the
  partition's first sectors are rewritten, @0..114688), so files are cached
  once per session.

## Rocket Dash

- The dash's heat haze: the scene goes into a 512x384 linear render target
  (viewport 512x288), then one full-screen quad (XYZRHW, pixel shader with
  texture modes PROJECT2D, BUMPENVMAP) draws it back: stage 0 an R5G6B5
  128x128 ripple map, stage 1 the target in texel coordinates (0..512,
  0..288), bump matrix 2, 0, 0, 2. The HUD is drawn after it.
- The dash sizes its picture's area of the render target from the
  projection it reads back through CMGameGL's GetTransform (virtual,
  0x00154B20: object, state, out, transposed; state 1 returns the setter's
  copy at 0x00271298): 512 wide by 512 * m00 / m11 high, 384 at 4:3
  (0x000636D0, the call returning to 0x000636E7). The vertex programs'
  projection constants are read back the same way (0x0014E930, returning
  to 0x0014E971 and its neighbours), so only the dash's read may be
  given the unwidened projection.
- The dash's view comes from the camera's setter too (x scale 0.75 at
  16:9, y 1.78 = 512/288), with the projection's w column scaled to 0.77
  (a zoom: x and y effectively / 0.77). CMGameGL's transform call is
  0x00154CA0 (stdcall object, state, matrix; state 1 projection, matrix -1
  the object's stack top at +0x64).

## Sticks and turning

- 0x00013AA0 makes the pad's six axes into floats in -1..1 (eax: the
  whole numbers, ecx: the floats; plain `ret`): left x, left y (up -1),
  right x, two more, right y (up -1); seen with the test script's sticks.
  Port 1's are at 0x00233F10 (in the input object
  at 0x00233EC0, whose pointer is at 0x00233CA0); copies at +0x60 and,
  for the right x, at 0x002341E4 and 0x002343D4.
- The left x turns the player: in the movement states (0x0005B630 and its
  neighbours, `this`+0x64 the left x) the turn is added to the heading, a
  whole number in 65536ths of a turn that is not wrapped, at +0x44 of the
  player's motion object (also +0x54, +0x84, +0x94), and the matrix at
  +0x10 is turned by it (0x0014BCD0). Full over: 0x2AA a frame, about
  3.75 degrees (225 a second). The player's motion object is at 0x00263358
  (filled by the game manager's "player 0", 0x000CA370; its character's
  +8). 0x002393D8 is only a field of the frame's update list (24-byte
  entries from 0x00239388) that often holds the player's character; 0x00237A44 is the motion
  object last worked on, the player's except while a shot is fired.
- L trigger jumps (about 14 units up and down in 50 frames), R trigger
  fires.
- The 180 degree turn: the R stick's click with the right stick held back
  (down) turns the player round standing still in about 15 frames; either
  alone does nothing. The R stick's click with the left stick to a side
  turns that way fast. Our 180 turn key (`input_hle.c`) holds the click
  and the right stick back for 0.3 s.
- The right x only twists the upper body, about 40 degrees each way at
  full, springing back on release; the heading does not change.
- The motion object: +0x00 the position, +0x10 the velocity (a vector a
  frame, kept along the heading by the movement states and turned with
  it), +0x20 the heading as (sin, 0, cos). 0x000212F0 is a character's
  physics step (ecx the character, +8 its motion object; plain `ret`):
  position plus velocity, walls and floors. Walking forward at full is
  about 1.15 a frame; turning while walking is 1.25 degrees a frame, a
  third of turning standing still.
- Sticks: Modern (`src/guest/modern_sticks.c`): the left stick becomes
  straight forward or back as far as it is pushed, the right x becomes the
  left x (the turn), and the physics step gets the velocity turned by the
  stick's angle and turned back after. Seen in the cloud: strafes at the
  walking speed, momentum keeps its direction.

## Game state and missions

- The game's state is at 0x00200B28 (its pointer at 0x00233D90): +0 the
  mission (1..25, stage files `st%02d_*` from 0x0004C390; 16 loads
  `st01`), +8 a copy, +0x18 the title's choice.
- The title's menu (0x00138CAD) walks a table at 0x001EDA98 of eight
  developer entries (New Game, Load Game, Option, Challenge, Briefing,
  Stage Select, Map Edit, Demo); the retail menu offers the first two or
  three. 0x00064280 maps the choice to the next scene: New Game sets the
  mission to 16 and goes to its briefing (scene 14); Stage Select's scene
  (0x0C) loops forever drawing an empty list in the retail game.
- Health: the player's character (0x002393D8) +0xA44, a whole number,
  500 at mission 2's start, down 10 or 60 a hit; +0xA48 and +0xA4C hold
  400. The HUD keeps a copy (health, shown health, the most: 500). Hits
  also count up the game state's +0x98; shots fired its +0x84.
- That health is +0x194 of the character's motion object (its +8, which
  lies inside the character), 500 at most. A hit, 0x0001D740 (thiscall on
  the character), takes the damage waiting at the motion object's +0x188
  (less a fifth or a tenth with armour, by flags at +0x280's +0x90/+0x8C),
  keeps the result to 0..500 (0x0014B880), and at 0 the character dies
  in the same call, unless +0x280's +0xA0 has bit 31 (then: back to 500).
  With the character's +0x1C set, the hit leaves health at 500. Pickups
  (0x0001CD60, 0x000201B0) add 60 or 120, up to 500.
- Attract demo: the game state's +0x28 has bit 2 while one plays (bit 1
  while one is recorded); 0x0002ACD0 loads `reckey%02d.bin` for it. The
  demo replays recorded presses: two runs give the player the same path
  frame for frame, and Modern right stick or Invert Y don't change it.
- GVP (the money for parts, "Your GVP will be used to buy parts") is the
  int at MEM32(0x00233D30)+0x27DC (the progress block, 0x00fa25a0 in a
  run; 0 on a new game). The results screen (0x0016D100, its values at
  +0x27EC, each shown up to 99,999,999) adds a mission's GVP to it,
  clamped to 0x7FFFFFFF by 0x0014B830. Power Up shows it in 8 digits:
  99,999,999 fits. Writing it there shows at once in Power Up.

## Vibration

The game vibrates the pad only when the player is hit. Boost, jumps and
weapons never ask for it (checked in the code and in runs firing every
weapon and boosting).

- 0x0001EFA0 (a hit-reaction method, also in a table in .rdata) calls
  0x0001E480 with strength 1.0, 0.7 or 0.4 for the hit's size (flags
  0x200, 0x100, 0x80 at +0x148 of the player state).
- 0x0001E480 picks the motors (left, right or both) and calls 0x00014890,
  then 0x00014800 (player, left, right). That scales by the game's own
  strength (float at +0xA80), drops values under 500 and stores them at
  +0xA84/+0xA94 per player.
- 0x00015F70, every frame, sends changed values to the pad's device as a
  property (0x1CAAC0, size 0x18). It sends zero instead after 180 frames,
  or while bits 3 of byte +0x28 in 0x233D90's object are set. The device
  (0x0016A610) keeps them at +0x480, and the per-pad update (0x00169E80) calls XInputSetState when they change.

## Boost effect

The boost draws a full-screen effect through a pixel shader (one stage,
d9301010...) into a 512x384 R5G6B5 render target at 0x01501000. The
first boost in a data folder makes that shader and its pipeline (about
136 ms and 400 ms on a Windows PC, 9 pictures held); `pipelines.bin`
keeps the pipeline, so later runs build it in the background at start
and the boost does not stall.
