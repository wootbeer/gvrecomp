/*
 * DirectSound, replaced at its API.
 *
 * Concept of Love's (JSRF, XDK 4134), which Orta Recomp grew (3D voices,
 * I3DL2 reverb, mix bins) and gave back. GunValkyrie is XDK 4134 too: each
 * entry point the game calls (29, all named by XbSymbolDatabase) is JSRF's
 * hook at GunValkyrie's address (tools/xbe_match.py, the names where the
 * small wrappers only looked alike), its `ret N` checked in GunValkyrie's
 * code; SetMixBinVolumes, which JSRF did not call, is Orta's (a DSMIXBINS
 * pointer in 4134 as in 4928). JSRF's hooks for entry points GunValkyrie
 * does not call were left out. No DirectSoundStream: GunValkyrie (and
 * CRI's ADX output, RNADS) uses buffers only.
 *
 * The title links the XDK's DirectSound library, which drives the Xbox's
 * MCPX audio processor directly; with no such hardware its DirectSoundCreate
 * fails with DSERR_NODRIVER and the title quits. Every DirectSound entry
 * point the game itself calls is replaced here and routed to our mixer
 * (src/audio/mixer.c). The library's internals are then never reached.
 *
 * Conventions: each function is __stdcall. At entry g_esp points at the
 * return address and argument n is at g_esp + 4 + 4n. Each one pops the
 * return address and exactly the argument bytes the original's `ret N` did
 * (measured from the binary), and returns its HRESULT in g_eax.
 *
 * Objects handed to the game are small blocks of guest memory holding a tag
 * and our ids; the game treats them as opaque interface pointers.
 *
 * Not implemented yet, accepted and recorded: envelopes (SetEG), LFOs,
 * filters, I3DL2 source HF levels, obstruction and occlusion, and the DSP
 * image's effects other than its I3DL2 reverb (src/audio/reverb.c, which
 * runs on the image's own numbers). GVR_DSOUND_TRACE=1 logs every call.
 */

#include "recomp_types.h"

#include "audio/mixer.h"
#include "config.h"
#include "xbox_memory_layout.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define ARG(n)      MEM32(g_esp + 4 + 4 * (n))
#define RETURN(argbytes, hr) do { g_eax = (uint32_t)(hr); g_esp += 4 + (argbytes); return; } while (0)

#define DS_OK               0x00000000u
#define DSERR_INVALIDCALL   0x88780032u
#define DSERR_OUTOFMEMORY   0x8007000Eu

#define TAG_DSOUND  0x53564C43u     /* "CLVS" */
#define TAG_BUFFER  0x46564C43u     /* "CLVF" */

/* Object layout in guest memory. */
#define OBJ_TAG     0
#define OBJ_VOICE   4
#define OBJ_REFS    8
#define OBJ_DATA    12   /* buffer memory we allocated, if any */
#define OBJ_BYTES   16
#define OBJ_SIZE    32

static uint32_t the_dsound;

/* 3D state of DSBCAPS_CTRL3D buffers, by voice id (see "3D sound"). */
#define DS3DMODE_HEADRELATIVE 1
#define DS3DMODE_DISABLE      2
#define MAX_3D                513     /* voice ids are 1..512 */

static struct {
    float pos[3], front[3], top[3], rolloff;
} listener = { {0, 0, 0}, {0, 0, 1}, {0, 1, 0}, 1.0f };

static struct {
    bool  used;
    float pos[3], min_dist, max_dist;
    float rolloff;          /* its own rolloff factor (SetRolloffFactor); < 0: the listener's */
    uint32_t mode;
    bool  dirty, levels;    /* settings held for the commit; levels: direct and room too */
    int32_t direct, room;   /* I3DL2 source levels held */
} src3d[MAX_3D];

/* The listener's settings held for the commit, and its environment. */
static bool listener_dirty, env_held, env_conv;
static gvr_i3dl2 held_env;
static uint32_t held_conv[GVR_REVERB_CONV_WORDS];
static void commit_3d(void);
static void commit_source(int id);
#define DS3D_DEFERRED 1u

static int trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *v = getenv("GVR_DSOUND_TRACE");
        on = v && *v && *v != '0';
    }
    return on;
}

#define TRACE(...) do { if (trace_on()) SDL_Log("dsound: " __VA_ARGS__); } while (0)

static void note_once(const char *what)
{
    /* Each Xbox-only feature is reported the first time it is used. */
    static const char *seen[64];
    for (int i = 0; i < 64; i++) {
        if (seen[i] == what)
            return;
        if (!seen[i]) {
            seen[i] = what;
            SDL_Log("dsound: %s", what);
            return;
        }
    }
}

static int voice_of(uint32_t obj)
{
    if (!obj || MEM32(obj + OBJ_TAG) != TAG_BUFFER)
        return 0;
    return (int)MEM32(obj + OBJ_VOICE);
}

static uint32_t guest_alloc(uint32_t bytes)
{
    uint32_t va = xbox_HeapAlloc(bytes ? bytes : 4, 32);
    if (va)
        memset((void *)((uintptr_t)va + g_xbox_mem_offset), 0, bytes);
    return va;
}

/* ── IDirectSound ─────────────────────────────────────────────────────── */

/* DirectSoundCreate(pguid, ppDS, pUnkOuter) */
void sub_00191D57(void)
{
    uint32_t pp = ARG(1);

    if (!the_dsound) {
        gvr_mixer_init();
        the_dsound = guest_alloc(OBJ_SIZE);
        if (!the_dsound)
            RETURN(12, DSERR_OUTOFMEMORY);
        MEM32(the_dsound + OBJ_TAG) = TAG_DSOUND;
    }
    MEM32(the_dsound + OBJ_REFS) += 1;
    if (pp)
        MEM32(pp) = the_dsound;
    TRACE("DirectSoundCreate -> 0x%08x", the_dsound);
    RETURN(12, DS_OK);
}


/* IDirectSound_Release(pDS). The device lives for the whole run. */
void sub_001901C5(void)
{
    uint32_t ds = ARG(0), refs = 0;
    if (ds && MEM32(ds + OBJ_REFS))
        refs = (MEM32(ds + OBJ_REFS) -= 1);
    RETURN(4, refs);
}


/* IDirectSound_CreateSoundBuffer(pDS, pdsbd, ppBuffer, pUnkOuter) */
void sub_00191B9D(void)
{
    uint32_t desc = ARG(1), pp = ARG(2);
    uint32_t flags, bytes, wfx, mixbins, obj, data = 0;
    gvr_voice_desc vd;
    int id;

    if (!desc || !pp)
        RETURN(16, DSERR_INVALIDCALL);
    flags = MEM32(desc + 4);
    bytes = MEM32(desc + 8);
    wfx = MEM32(desc + 12);
    mixbins = MEM32(desc + 16);

    memset(&vd, 0, sizeof vd);
    vd.format = GVR_FMT_PCM16;
    vd.channels = 1;
    vd.sample_rate = 48000;
    vd.positional = (flags & 0x10) != 0;    /* DSBCAPS_CTRL3D */
    if (wfx) {
        uint16_t tag = MEM16(wfx), bits = MEM16(wfx + 14);
        vd.channels = MEM16(wfx + 2) == 2 ? 2 : 1;
        vd.sample_rate = MEM32(wfx + 4);
        if (tag == 0x0069) {
            vd.format = GVR_FMT_XADPCM;
            vd.samples_per_block = MEM16(wfx + 16) >= 2 ? MEM16(wfx + 18) : 64;
        } else {
            vd.format = bits == 8 ? GVR_FMT_PCM8 : GVR_FMT_PCM16;
            if (tag != 1)
                SDL_Log("dsound: unknown wave format 0x%04x, treating as PCM", tag);
        }
    }

    if (mixbins && MEM32(mixbins)) {
        uint32_t n = MEM32(mixbins), pairs = MEM32(mixbins + 4);
        for (uint32_t i = 0; i < n && i < GVR_MAX_VOICE_BINS && pairs; i++) {
            vd.bins[vd.bin_count].bin = MEM32(pairs + i * 8);
            vd.bins[vd.bin_count].volume = (int32_t)MEM32(pairs + i * 8 + 4);
            vd.bin_count++;
        }
    } else if (vd.positional) {
        /* DirectSound's default for a 3D buffer (0x0019923C): the 3D bins
         * (front left, back left, front right, back right) and the reverb
         * send. */
        static const uint32_t d3[5] = { GVR_BIN_3D_FRONT_LEFT, GVR_BIN_3D_BACK_LEFT, GVR_BIN_3D_FRONT_RIGHT,
                                        GVR_BIN_3D_BACK_RIGHT, GVR_BIN_I3DL2 };
        for (int i = 0; i < 5; i++)
            vd.bins[i].bin = d3[i];
        vd.bin_count = 5;
    } else {
        /* The default otherwise (0x0019813C): a mono buffer to both front
         * speakers, a stereo one left to left and right to right. */
        vd.bins[0].bin = GVR_BIN_FRONT_LEFT;
        vd.bins[1].bin = GVR_BIN_FRONT_RIGHT;
        vd.bin_count = 2;
    }

    if (bytes) {
        data = guest_alloc(bytes);
        if (!data)
            RETURN(16, DSERR_OUTOFMEMORY);
        vd.data = data;
        vd.bytes = bytes;
    }

    id = gvr_voice_create(&vd);
    obj = guest_alloc(OBJ_SIZE);
    if (!id || !obj)
        RETURN(16, DSERR_OUTOFMEMORY);
    /* DirectSound's default headroom (0x00191671, from the buffer set-up
     * 0x00191999): 0 for a 3D buffer (0x10) or flags 0x82000, else 600 mB.
     * The game sets 0 on its stereo streams itself; its mono 2D sounds
     * keep the 600, 6 dB under their volume. */
    if (!(flags & 0x82000) && !(flags & 0x10))
        gvr_voice_set_headroom(id, 600);
    MEM32(obj + OBJ_TAG) = TAG_BUFFER;
    if (id < MAX_3D) {
        memset(&src3d[id], 0, sizeof src3d[id]);
        src3d[id].used = vd.positional;
        src3d[id].rolloff = -1.0f;      /* the listener's until it has its own */
    }
    MEM32(obj + OBJ_VOICE) = (uint32_t)id;
    MEM32(obj + OBJ_REFS) = 1;
    MEM32(obj + OBJ_DATA) = data;
    MEM32(obj + OBJ_BYTES) = bytes;
    MEM32(pp) = obj;

    TRACE("CreateSoundBuffer voice %d", id);
    TRACE("CreateSoundBuffer flags 0x%x, %u bytes, %s %u ch %u Hz, %d bins -> 0x%08x",
          flags, bytes, vd.format == GVR_FMT_XADPCM ? "adpcm" : vd.format == GVR_FMT_PCM8 ? "pcm8" : "pcm16",
          vd.channels, vd.sample_rate, vd.bin_count, obj);
    for (int i = 0; i < vd.bin_count; i++)
        TRACE("  0x%08x bin %u volume %d", obj, vd.bins[i].bin, vd.bins[i].volume);
    RETURN(16, DS_OK);
}

/* DirectSoundUseFullHRTF() (called once during sound init): installs the
 * full HRTF functions, which apply_3d follows ("3D sound"). Takes no
 * arguments. */
void sub_001901F6(void)
{
    note_once("the game uses the Xbox's full HRTF (Sound > 3D sound)");
    g_esp += 4;
}

/* DirectSoundDoWork(): the mixer runs on its own thread. */
void sub_00190BF8(void)
{
    g_esp += 4;
}

/* IDirectSound_CommitDeferredSettings(pDS) */
void sub_001911C4(void)
{
    commit_3d();
    RETURN(4, DS_OK);
}

/* ── DSP effects image ─────────────────────────────────────────────────
 * The title loads a DSP program (reverb and the like) and then reads and
 * writes its parameters by effect index. We return a descriptor whose state
 * segments are plain memory, so parameter traffic works, and record it. */

#define FX_COUNT       32
#define FX_STATE_BYTES 4096
static uint32_t fx_desc;

/* Effect 0's state words, as the DSP's first frame leaves them (the
 * part DirectSound's conversion reads: words 0-0x45), or none. */
static uint32_t fx0_state[GVR_REVERB_STATE_WORDS];
static bool fx0_loaded;

/* The reverb's state from the image: plain words in the file (only the
 * code is scrambled). Layout: 0x804 the code's size in words, 0x80C the
 * states', code from 0x818 and the states after it, then the effect table
 * (a count, a word, 32 bytes an effect: code offset and size, state offset
 * and size, in bytes). */
static void load_reverb(uint32_t image, uint32_t bytes)
{
    uint32_t code_w, state_w, tab, off, size;

    if (!image || bytes < 0x818)
        return;
    code_w = MEM32(image + 0x804);
    state_w = MEM32(image + 0x80C);
    if (code_w > bytes / 4 || state_w > bytes / 4)
        return;
    tab = 0x818 + (code_w + state_w) * 4;
    if (tab + 8 + 32 > bytes || MEM32(image + tab) == 0)
        return;
    off = MEM32(image + tab + 8 + 8);
    size = MEM32(image + tab + 8 + 12);
    if (size != sizeof fx0_state || off > bytes || size > bytes - off)
        return;
    for (int i = 0; i < GVR_REVERB_STATE_WORDS; i++)
        fx0_state[i] = MEM32(image + off + 4 * (uint32_t)i);
    if (!gvr_reverb_image_ok(fx0_state, GVR_REVERB_STATE_WORDS)) {
        SDL_Log("dsound: the DSP image's effect 0 is not the reverb this build knows: no reverb");
        return;
    }
    gvr_mixer_reverb_image(fx0_state);
    /* What the effect's first frame writes before DirectSound reads it
     * back: its 31 buffer addresses (0x10 apart) and its 14 delay lines'
     * scratch bases, each after the last. */
    for (int i = 1; i < 31; i++)
        fx0_state[0x0b + i] = fx0_state[0x0b] + 0x10 * (uint32_t)i;
    fx0_state[0x2a] = fx0_state[0];
    for (int i = 1; i < 14; i++)
        fx0_state[0x2a + 2 * i] = fx0_state[0x28 + 2 * i] + fx0_state[0x29 + 2 * i] + 1;
    fx0_loaded = true;
    SDL_Log("dsound: the Xbox reverb loaded from the game's DSP image");
}

/* IDirectSound_DownloadEffectsImage(pDS, pvImage, dwSize, pImageLoc, ppDesc) */
void sub_00190A99(void)
{
    uint32_t pp = ARG(4);

    TRACE("DownloadEffectsImage %u bytes at 0x%08x, image loc 0x%08x", ARG(2), ARG(1), ARG(3));
    if (!fx0_loaded)
        load_reverb(ARG(1), ARG(2));
    if (!fx_desc) {
        fx_desc = guest_alloc(8 + FX_COUNT * 32);
        if (!fx_desc)
            RETURN(20, DSERR_OUTOFMEMORY);
        MEM32(fx_desc) = FX_COUNT;
        for (int i = 0; i < FX_COUNT; i++) {
            uint32_t map = fx_desc + 8 + (uint32_t)i * 32;
            MEM32(map + 8) = guest_alloc(FX_STATE_BYTES);    /* lpvStateSegment */
            MEM32(map + 12) = FX_STATE_BYTES;
        }
    }
    if (pp)
        MEM32(pp) = fx_desc;
    RETURN(20, DS_OK);
}

/* A guest __thiscall function with no arguments. */
static bool call_guest_this(uint32_t fn_va, uint32_t self)
{
    recomp_func_t fn = recomp_lookup_manual(fn_va);

    if (!fn)
        fn = recomp_lookup(fn_va);
    if (!fn)
        return false;
    g_ecx = self;
    g_esp -= 4;
    MEM32(g_esp) = 0;   /* return address; the callee pops it */
    fn();
    return true;
}

/* The reverb's words for a listener, by DirectSound's own conversion run
 * as the library runs it on a commit (0x00192D94): on an object holding a
 * pointer to the listener's fields and the effect's state, first the delay
 * line sizes' conversion (0x00196E2A), then the whole conversion
 * (0x001972EB), which converts those sizes a second time. Its words 0x46
 * on go to the DSP. */
static bool convert_i3dl2(uint32_t params, uint32_t *conv)
{
    static uint32_t obj;

    if (!fx0_loaded)
        return false;
    if (!obj && !(obj = guest_alloc(4 + sizeof fx0_state)))
        return false;
    MEM32(obj) = params;
    for (int i = 0; i < GVR_REVERB_STATE_WORDS; i++)
        MEM32(obj + 4 + 4 * (uint32_t)i) = fx0_state[i];
    if (!call_guest_this(0x00196E2A, obj) || !call_guest_this(0x001972EB, obj))
        return false;
    for (int i = 0; i < GVR_REVERB_CONV_WORDS; i++)
        conv[i] = MEM32(obj + 4 + 4 * (uint32_t)(GVR_REVERB_CONV_FIRST + i)) & 0xffffff;
    return true;
}



/* ── 3D sound ─────────────────────────────────────────────────────────
 * DSBCAPS_CTRL3D buffers, placed as GunValkyrie's DirectSound does: the
 * game calls DirectSoundUseFullHRTF (0x001901F6), which installs XDK 4134's
 * full HRTF functions (CHRTFSource_SetFullHRTF5Channel, 0x00190127):
 *  - distance (0x001920AA): the source's position less the listener's (a
 *    head-relative one's as it is), still measured on the listener's axes;
 *  - azimuth (0x001920F6), no elevation in this version: of the distances
 *    ahead (f) and to the right (x), 45 |x| / |f| degrees when |f| > |x|,
 *    else 90 - 45 |f| / |x|; 180 less that behind, negative to the left;
 *  - the volume by distance (0x001921C7), rolloff the listener's times the
 *    buffer's: 0 dB within the minimum distance, then -2000 log10 of
 *    d / min x rolloff (0 dB while that is under 1), and from the maximum
 *    distance on of (max / min - 1) x rolloff + 1. Not the textbook
 *    min / (min + rolloff (d - min)) between the two;
 *  - on 5.1 the front and back shares (0x0019223C, below); otherwise all
 *    front;
 *  - the HRTF pair for the azimuth (0x00192399, below).
 * Sound > 3D sound Off keeps the distance and pans instead (equal power;
 * on Headphones a model head, on 5.1 around the four corners). No cones or
 * Doppler: the game sets neither.
 *
 * Every 3D setting the game makes is DS3D_DEFERRED: DirectSound notes it
 * and works nothing out until CommitDeferredSettings (0x00190C3C), which
 * the game calls once its sound update is done (0x0010CCBB, 0x0010DC68), so
 * the listener and all the sounds move together. A setting on the listener
 * that is not deferred commits everything (0x001914AC), one on a buffer
 * only that buffer (0x00190E6A); so does starting a stopped 3D buffer
 * (0x0019482C). DirectSoundDoWork leaves them alone (0x00192F4D). */

static float fget(uint32_t va)
{
    uint32_t v = MEM32(va);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

static float fval(uint32_t v)
{
    float f;
    memcpy(&f, &v, 4);
    return f;
}

/* DirectSound's volumes are whole hundredths of a dB (truncated). */
static float mb_gain(int mb)
{
    return mb <= -10000 ? 0.0f : powf(10.0f, (float)mb / 2000.0f);
}

/* 0x00191F57: a power share (0..1) as a volume, 1000 log10 (share). */
static float share_gain(float share)
{
    if (share <= 0.0f)
        return 0.0f;
    if (share >= 1.0f)
        return 1.0f;
    return mb_gain((int)(1000.0f * log10f(share)));
}

/* 0x00192399: the HRTF filter pair for an azimuth, from the table of 61
 * pairs of 32-byte entries at 0x001981F8, by 3 degrees from 180 (first)
 * to 0. |az| + 1.5 truncated, then to a multiple of 3 below; on 5.1 a
 * sound behind is folded onto the front (the speaker pairs place it). An
 * entry is 31 taps, newest sample first; the pair's first entry is the ear
 * away from the sound, its byte 31 the delay in 48 kHz samples (the same
 * layout as Orta's). DirectSound (0x00193DFD) sends the bytes to the APU
 * as they are (methods 0x400-0x43C), so they are the chip's own format: a
 * tap is a minifloat, sign, 3 bits of exponent and 4 of mantissa, m or
 * (16 + m) << (e - 1) in 2048ths (0x7F = 31/32), as measured on retail
 * hardware (Ryzee119's xbox-apu-hrtf, the probes behind hakuX-lr; facts).
 * The level: / 2048, the format's own, with nothing added: GunValkyrie's
 * effects chain sends the 3D bins to the speakers at half level (facts,
 * dsp_chain.py), which the mixer does. Checked against Emusyne (an
 * emulator a player found matches console footage of Valley 1): with the
 * menu music matched to 0.1 dB, the player's shots were 4.9 dB over at
 * / 1024, so / 2048 is 1.1 dB under, inside the 1.7 dB two Emusyne
 * recordings differ by. (An earlier / 1024 fit was against menu music 5 dB
 * too loud: it is a 2D sound and lacked DirectSound's 600 mB headroom.
 * The Ninja Gaiden Black native port went back to / 2048 too: there the
 * 6 dB it had missed is that game's DSP program doubling the 3D bins.)
 * GVR_HRTF=n divides by n instead,
 * GVR_HRTF=0 turns the filters off. */
static float hrtf_scale(void)
{
    static float scale = -1.0f;
    if (scale < 0.0f) {
        const char *e = getenv("GVR_HRTF");
        scale = e ? (float)(atoi(e) > 0 ? atoi(e) : 0) : 2048.0f;
        if (e)
            SDL_Log("dsound: GVR_HRTF: %s %g", scale > 0.0f ? "HRTF taps /" : "off,", scale);
    }
    return scale;
}

static void hrtf_filters(float az, bool surround, float scale, float h[2][GVR_HRTF_TAPS], float delay[2])
{
    int a = (int)(fabsf(az) + 1.5f) / 3 * 3;
    uint32_t pair;

    if (surround && a > 90)
        a = 180 - a;
    if (a > 180)
        a = 0;
    pair = 0x001981F8u + (uint32_t)((180 - a) / 3) * 64u;
    for (int k = 0; k < 2; k++) {
        /* k 0: the far ear (the first entry), 1: the near ear */
        int ear = (az >= 0.0f) == (k == 0) ? 0 : 1;
        uint32_t ent = pair + 32u * (uint32_t)k;
        for (int i = 0; i < GVR_HRTF_TAPS; i++) {
            uint8_t b = MEM8(ent + (uint32_t)i);
            int e = (b >> 4) & 7, m = b & 15;
            float v = (float)(e ? (16 + m) << (e - 1) : m) / scale;
            h[ear][i] = b & 0x80 ? -v : v;
        }
        delay[ear] = k == 0 ? (float)(MEM8(pair + 31u) & 0x7F) : 0.0f;
    }
}

/* Settings > Sound > Head size (ours): the filters are of one head; for a
 * larger one the far ear hears a sound later and the ears' peaks and notches
 * are lower, both by its size. The taps are read at another speed (band
 * limited, as loud at the bottom). Normal leaves them alone. */
static void fit_head(float h[2][GVR_HRTF_TAPS], float delay[2])
{
    static const float sizes[GVR_HEAD_COUNT] = { 0.84f, 0.92f, 1.0f, 1.09f, 1.18f };
    static float k[GVR_HRTF_TAPS][GVR_HRTF_TAPS];
    static int made = GVR_HEAD_NORMAL;
    int head = gvr_settings_get()->head_size;

    if (head == GVR_HEAD_NORMAL || head < 0 || head >= GVR_HEAD_COUNT)
        return;
    if (head != made) {
        float size = sizes[head], band = size < 1.0f ? size : 1.0f;
        for (int n = 0; n < GVR_HRTF_TAPS; n++)
            for (int i = 0; i < GVR_HRTF_TAPS; i++) {
                float x = 3.14159265f * band * ((float)n / size - (float)i);
                k[n][i] = (fabsf(x) < 1e-4f ? 1.0f : sinf(x) / x) * band / size;
            }
        made = head;
    }
    for (int ear = 0; ear < 2; ear++) {
        float from[GVR_HRTF_TAPS];
        memcpy(from, h[ear], sizeof from);
        for (int n = 0; n < GVR_HRTF_TAPS; n++) {
            float sum = 0.0f;
            for (int i = 0; i < GVR_HRTF_TAPS; i++)
                sum += from[i] * k[n][i];
            h[ear][n] = sum;
        }
        delay[ear] = floorf(delay[ear] * sizes[head] + 0.5f);
    }
}

/* 0x0019223C, on 5.1: the back pair's share of the power, |az| / 90 - 0.5
 * held to 0..1 (all front within 45 degrees of ahead, all back within 45
 * of behind); a source nearer than half a unit (its distance times the
 * listener's distance factor and the buffer's, both 1 here) is drawn
 * towards even by half its distance. */
static float back_share(float az, float d)
{
    float v = fabsf(az) / 90.0f - 0.5f;
    v = v > 1.0f ? 1.0f : v < 0.0f ? 0.0f : v;
    if (d < 0.5f)
        v = 0.5f + (v - 0.5f) * d * 0.5f;
    return v;
}

static void apply_3d(int id)
{
    float rel[3], right[3], d, g = 1.0f, x = 0.0f, fz = 0.0f, az = 0.0f;
    const float *f = listener.front, *t = listener.top;

    if (id <= 0 || id >= MAX_3D || !src3d[id].used)
        return;
    if (src3d[id].mode == DS3DMODE_DISABLE) {
        gvr_voice_set_3d_distance(id, 1.0f);
        gvr_voice_set_3d(id, 1.0f, 1.0f);
        return;
    }
    for (int k = 0; k < 3; k++)
        rel[k] = src3d[id].pos[k] - (src3d[id].mode == DS3DMODE_HEADRELATIVE ? 0.0f : listener.pos[k]);
    d = sqrtf(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]);
    {
        float mn = src3d[id].min_dist > 0 ? src3d[id].min_dist : 1.0f;
        float mx = src3d[id].max_dist > 0 ? src3d[id].max_dist : 1e9f;
        float ro = listener.rolloff * (src3d[id].rolloff >= 0.0f ? src3d[id].rolloff : 1.0f);
        if (mn < d && ro > 0.0f) {
            float v = mx > d ? d / mn * ro : (mx / mn - 1.0f) * ro + 1.0f;
            if (v >= 1.0f)
                g = mb_gain((int)(-2000.0f * log10f(v)));
        }
    }
    gvr_voice_set_3d_distance(id, g);
    /* The listener's axes: ahead, and right = top x front (D3D is left-handed). */
    right[0] = t[1] * f[2] - t[2] * f[1];
    right[1] = t[2] * f[0] - t[0] * f[2];
    right[2] = t[0] * f[1] - t[1] * f[0];
    {
        float nr = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
        float nf = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (nr > 1e-6f)
            x = (rel[0] * right[0] + rel[1] * right[1] + rel[2] * right[2]) / nr;
        if (nf > 1e-6f)
            fz = (rel[0] * f[0] + rel[1] * f[1] + rel[2] * f[2]) / nf;
    }
    if (d > 0.0f) {
        float af = fabsf(fz), ax = fabsf(x);
        if (af > ax)
            az = 45.0f * ax / af;
        else if (ax != 0.0f)
            az = 90.0f - 45.0f * af / ax;
        if (fz < 0.0f)
            az = 180.0f - az;
        if (x < 0.0f)
            az = -az;
    }
    if (gvr_settings_get()->hrtf && hrtf_scale() > 0.0f) {
        bool surround = GVR_AUDIO_IS_SURROUND(gvr_settings_get()->audio_out);
        float h[2][GVR_HRTF_TAPS], delay[2], back = surround ? back_share(az, d) : 0.0f;
        float front = 1.0f - back, side = 0.0f;

        /* 7.1 (ours): what the Xbox plays from both pairs, for a sound
         * beside the player, has speakers of its own. */
        if (gvr_settings_get()->audio_out == GVR_AUDIO_SURROUND71) {
            side = 1.0f - fabsf(2.0f * back - 1.0f);
            front = 1.0f - 2.0f * back;
            back = 2.0f * back - 1.0f;
        }
        hrtf_filters(az, surround, hrtf_scale(), h, delay);
        fit_head(h, delay);
        gvr_voice_set_3d_hrtf(id, g, h, delay, share_gain(front), share_gain(back), share_gain(side));
        return;
    }
    /* 3D sound Off: Headphones (a model head) and 5.1 (around four
     * speakers) place it ahead or behind as well; else an equal-power pan. */
    if (d > 1e-6f) {
        x /= d;
        fz /= d;
    }
    if (gvr_settings_get()->audio_out == GVR_AUDIO_HEADPHONES) {
        gvr_voice_set_3d_ears(id, g, x, fz);
        return;
    }
    if (GVR_AUDIO_IS_SURROUND(gvr_settings_get()->audio_out)) {
        gvr_voice_set_3d_surround(id, g, x, fz);
        return;
    }
    /* Equal-power pan: a source straight ahead is -3 dB in each ear. */
    gvr_voice_set_3d(id, g * sqrtf(0.5f * (1.0f - x)), g * sqrtf(0.5f * (1.0f + x)));
}

/* What a buffer was set to and holds. */
static void commit_source(int id)
{
    if (src3d[id].levels)
        gvr_voice_set_i3dl2(id, src3d[id].direct, src3d[id].room);
    apply_3d(id);
    src3d[id].dirty = src3d[id].levels = false;
}

/* CommitDeferredSettings: all at once, no block mixed in between. */
static void commit_3d(void)
{
    gvr_mixer_hold(true);
    if (env_held)
        gvr_mixer_set_i3dl2(&held_env, env_conv ? held_conv : NULL);
    for (int id = 1; id < MAX_3D; id++)
        if (src3d[id].used && (listener_dirty || src3d[id].dirty))
            commit_source(id);
    env_held = listener_dirty = false;
    gvr_mixer_hold(false);
}

static void listener_set(uint32_t apply)
{
    listener_dirty = true;
    if (!(apply & DS3D_DEFERRED))
        commit_3d();
}

static void source_set(int id, uint32_t apply)
{
    src3d[id].dirty = true;
    if (!(apply & DS3D_DEFERRED)) {
        gvr_mixer_hold(true);
        commit_source(id);
        gvr_mixer_hold(false);
    }
}

/* IDirectSound_SetOrientation(pDS, xFront, yFront, zFront, xTop, yTop, zTop, apply) */
void sub_00191865(void)
{
    for (int k = 0; k < 3; k++) {
        listener.front[k] = fval(ARG(1 + k));
        listener.top[k] = fval(ARG(4 + k));
    }
    listener_set(ARG(7));
    RETURN(32, DS_OK);
}

/* IDirectSound_SetPosition(pDS, x, y, z, apply) */
void sub_001918AF(void)
{
    for (int k = 0; k < 3; k++)
        listener.pos[k] = fval(ARG(1 + k));
    TRACE("listener SetPosition %g %g %g", listener.pos[0], listener.pos[1], listener.pos[2]);
    listener_set(ARG(4));
    RETURN(20, DS_OK);
}

void sub_001918E4(void) { RETURN(20, DS_OK); }  /* SetVelocity */
/* IDirectSound_SetI3DL2Listener(pDS, pds3dl, dwApply). DSI3DL2LISTENER:
 * lRoom, lRoomHF, flRoomRolloffFactor, flDecayTime, flDecayHFRatio,
 * lReflections, flReflectionsDelay, lReverb, flReverbDelay, flDiffusion,
 * flDensity, flHFReference. */
void sub_00191919(void)
{
    uint32_t p = ARG(1);

    if (p) {
        gvr_i3dl2 env = {
            .room = (int32_t)MEM32(p), .room_hf = (int32_t)MEM32(p + 4),
            .room_rolloff = fval(MEM32(p + 8)), .decay_time = fval(MEM32(p + 12)),
            .decay_hf_ratio = fval(MEM32(p + 16)), .reflections = (int32_t)MEM32(p + 20),
            .reflections_delay = fval(MEM32(p + 24)), .reverb = (int32_t)MEM32(p + 28),
            .reverb_delay = fval(MEM32(p + 32)), .diffusion = fval(MEM32(p + 36)),
            .density = fval(MEM32(p + 40)), .hf_reference = fval(MEM32(p + 44)),
        };
        held_env = env;
        env_conv = convert_i3dl2(p, held_conv);
        env_held = true;
        if (!(ARG(2) & DS3D_DEFERRED))
            commit_3d();
    }
    if (p)
        TRACE("SetI3DL2Listener room %d hf %d rolloff %.2f decay %.2f s hf ratio %.2f "
              "reflections %d delay %.3f reverb %d delay %.3f diffusion %.0f density %.0f "
              "hf ref %.0f", (int32_t)MEM32(p), (int32_t)MEM32(p + 4), fval(MEM32(p + 8)),
              fval(MEM32(p + 12)), fval(MEM32(p + 16)), (int32_t)MEM32(p + 20),
              fval(MEM32(p + 24)), (int32_t)MEM32(p + 28), fval(MEM32(p + 32)),
              fval(MEM32(p + 36)), fval(MEM32(p + 40)), fval(MEM32(p + 44)));
    RETURN(12, DS_OK);
}

/* ── IDirectSoundBuffer ───────────────────────────────────────────────── */


/* IDirectSoundBuffer_Release(pBuf) */
void sub_001901E0(void)
{
    uint32_t b = ARG(0), refs = 0;
    int id = voice_of(b);

    if (id && MEM32(b + OBJ_REFS)) {
        refs = (MEM32(b + OBJ_REFS) -= 1);
        if (!refs) {
            if (id < MAX_3D)
                src3d[id].used = false;
            gvr_voice_destroy(id);
            MEM32(b + OBJ_TAG) = 0;
            if (MEM32(b + OBJ_DATA))
                xbox_HeapFree(MEM32(b + OBJ_DATA));
            xbox_HeapFree(b);
        }
    }
    TRACE("Release 0x%08x (voice %d) -> %u", b, id, refs);
    RETURN(4, refs);
}

/* IDirectSoundBuffer_SetBufferData(pBuf, pvData, dwBytes): play the game's
 * own memory. */
void sub_00191939(void)
{
    int id = voice_of(ARG(0));
    if (!id)
        RETURN(12, DSERR_INVALIDCALL);
    gvr_voice_set_data(id, ARG(1), ARG(2));
    TRACE("SetBufferData 0x%08x: 0x%08x, %u bytes", ARG(0), ARG(1), ARG(2));
    RETURN(12, DS_OK);
}

/* IDirectSoundBuffer_Lock(pBuf, offset, bytes, ppv1, pdw1, ppv2, pdw2, flags) */
void sub_00190BC8(void)
{
    uint32_t b = ARG(0), off = ARG(1), n = ARG(2), flags = ARG(7);
    uint32_t data = MEM32(b + OBJ_DATA), size = MEM32(b + OBJ_BYTES);
    uint32_t n1, n2;
    int id = voice_of(b);

    if (!id || !data || !size)
        RETURN(32, DSERR_INVALIDCALL);
    if (flags & 2)              /* DSBLOCK_ENTIREBUFFER */
        off = 0, n = size;
    else if (flags & 1)         /* DSBLOCK_FROMWRITECURSOR */
        off = gvr_voice_position(id);
    off %= size;
    if (n > size)
        n = size;
    n1 = size - off < n ? size - off : n;
    n2 = n - n1;
    TRACE("Lock 0x%08x offset %u, %u bytes, flags 0x%x", b, off, n, flags);
    if (ARG(3)) MEM32(ARG(3)) = data + off;
    if (ARG(4)) MEM32(ARG(4)) = n1;
    if (ARG(5)) MEM32(ARG(5)) = n2 ? data : 0;
    if (ARG(6)) MEM32(ARG(6)) = n2;
    RETURN(32, DS_OK);
}

/* IDirectSoundBuffer_Unlock: nothing to do, the voice reads the memory. */
void sub_001901DB(void) { RETURN(20, DS_OK); }

/* IDirectSoundBuffer_Play(pBuf, reserved1, reserved2, flags) */
void sub_00190B14(void)
{
    int id = voice_of(ARG(0));
    if (!id)
        RETURN(16, DSERR_INVALIDCALL);
    if (id < MAX_3D && src3d[id].used && !gvr_voice_playing(id, NULL)) {
        gvr_mixer_hold(true);   /* a 3D buffer takes what it holds as it starts */
        commit_source(id);
        gvr_mixer_hold(false);
    }
    if (ARG(3) & 2)             /* DSBPLAY_FROMSTART */
        gvr_voice_set_position(id, 0);
    gvr_voice_play(id, (ARG(3) & 1) != 0);
    TRACE("Play 0x%08x flags 0x%x", ARG(0), ARG(3));
    RETURN(16, DS_OK);
}

/* IDirectSoundBuffer_Stop(pBuf) */
void sub_00190B38(void)
{
    int id = voice_of(ARG(0));
    if (id)
        gvr_voice_stop(id);
    TRACE("Stop 0x%08x", ARG(0));
    RETURN(4, DS_OK);
}

/* IDirectSoundBuffer_GetStatus(pBuf, pdwStatus) */
void sub_00190B70(void)
{
    int id = voice_of(ARG(0));
    bool looping = false, playing = id && gvr_voice_playing(id, &looping);
    if (ARG(1))
        MEM32(ARG(1)) = (playing ? 1u : 0u) | (playing && looping ? 4u : 0u);
    TRACE("GetStatus 0x%08x -> %s", ARG(0), playing ? "playing" : "stopped");
    RETURN(8, id ? DS_OK : DSERR_INVALIDCALL);
}

/* IDirectSoundBuffer_GetCurrentPosition(pBuf, pdwPlay, pdwWrite) */
void sub_00190B8C(void)
{
    int id = voice_of(ARG(0));
    uint32_t pos = id ? gvr_voice_position(id) : 0;
    TRACE("GetCurrentPosition 0x%08x -> %u", ARG(0), pos);
    if (ARG(1)) MEM32(ARG(1)) = pos;
    if (ARG(2)) MEM32(ARG(2)) = pos;
    RETURN(12, id ? DS_OK : DSERR_INVALIDCALL);
}

/* IDirectSoundBuffer_SetCurrentPosition(pBuf, dwOffset) */
void sub_00190BAC(void)
{
    int id = voice_of(ARG(0));
    if (id)
        gvr_voice_set_position(id, ARG(1));
    RETURN(8, DS_OK);
}

/* IDirectSoundBuffer_SetLoopRegion(pBuf, dwStart, dwLength) */
void sub_00190B50(void)
{
    int id = voice_of(ARG(0));
    if (id)
        gvr_voice_set_loop_region(id, ARG(1), ARG(2));
    TRACE("SetLoopRegion 0x%08x %u, %u bytes", ARG(0), ARG(1), ARG(2));
    RETURN(12, DS_OK);
}

/* IDirectSoundBuffer_SetVolume(pBuf, lVolume) */
void sub_00190AC0(void)
{
    int id = voice_of(ARG(0));
    if (id)
        gvr_voice_set_volume(id, (int32_t)ARG(1));
    TRACE("SetVolume 0x%08x %d", ARG(0), (int32_t)ARG(1));
    RETURN(8, DS_OK);
}

/* IDirectSoundBuffer_SetHeadroom(pBuf, dwHeadroom) */
void sub_00190ADC(void)
{
    int id = voice_of(ARG(0));
    if (id)
        gvr_voice_set_headroom(id, ARG(1));
    TRACE("SetHeadroom 0x%08x %u", ARG(0), ARG(1));
    RETURN(8, DS_OK);
}

/* IDirectSoundBuffer_SetMixBinVolumes(pBuf, pMixBins): new volumes for the
 * listed bins; DirectSound keeps a volume per bin, and only the bins the
 * buffer feeds are heard. */
void sub_00190AF8(void)
{
    int id = voice_of(ARG(0));
    uint32_t mb = ARG(1);
    gvr_voice_bin bins[GVR_MAX_VOICE_BINS];
    int n = 0;

    if (id && mb) {
        uint32_t count = MEM32(mb), pairs = MEM32(mb + 4);
        for (uint32_t i = 0; i < count && n < GVR_MAX_VOICE_BINS && pairs; i++, n++) {
            bins[n].bin = MEM32(pairs + i * 8);
            bins[n].volume = (int32_t)MEM32(pairs + i * 8 + 4);
        }
        gvr_voice_set_bin_volumes(id, bins, n);
    }
    for (int i = 0; i < n; i++)
        TRACE("  0x%08x bin %u volume %d", ARG(0), bins[i].bin, bins[i].volume);
    RETURN(8, DS_OK);
}

/* IDirectSoundBuffer_SetFrequency(pBuf, dwFrequency) */
void sub_001911DC(void)
{
    int id = voice_of(ARG(0));
    TRACE("SetFrequency 0x%08x %u Hz", ARG(0), ARG(1));
    if (id)
        gvr_voice_set_frequency(id, ARG(1));
    RETURN(8, DS_OK);
}



/* Per-buffer 3D state (see "3D sound" above). */
static int src_of(uint32_t buf)
{
    int id = voice_of(buf);
    return id > 0 && id < MAX_3D && src3d[id].used ? id : 0;
}





/* IDirectSoundBuffer_SetPosition(pBuf, x, y, z, apply) */
void sub_001911F8(void)
{
    int id = src_of(ARG(0));
    if (id) {
        for (int k = 0; k < 3; k++)
            src3d[id].pos[k] = fval(ARG(1 + k));
        TRACE("3D 0x%08x SetPosition %g %g %g apply %u", ARG(0), src3d[id].pos[0], src3d[id].pos[1],
              src3d[id].pos[2], ARG(4));
        source_set(id, ARG(4));
    }
    RETURN(20, DS_OK);
}
void sub_0019122D(void) { RETURN(20, DS_OK); }  /* SetVelocity */
/* IDirectSoundBuffer_SetRolloffFactor(pBuf, flRolloffFactor, dwApply): the
 * buffer's own. GunValkyrie gives its 3D sounds 0.1 (the listener is the
 * camera, the player's own shots about 4 units from it); taken as 1
 * (before), they were 9 dB too quiet and far sounds 20 dB (issue 11). */
void sub_00191262(void)
{
    int id = src_of(ARG(0));
    if (id) {
        float ro = fval(ARG(1));
        if (ro >= 0.0f && ro != src3d[id].rolloff) {
            TRACE("3D 0x%08x SetRolloffFactor %g", ARG(0), ro);
            src3d[id].rolloff = ro;
            source_set(id, ARG(2));
        }
    }
    RETURN(12, DS_OK);
}
/* SetI3DL2Source(pBuf, pds3db, dwApply). DSI3DL2BUFFER: lDirect, lDirectHF,
 * lRoom, lRoomHF, flRoomRolloffFactor, Obstruction {lHFLevel, flLFRatio},
 * Occlusion {lHFLevel, flLFRatio}. */
static void trace_i3dl2_source(const char *what, uint32_t obj, uint32_t p)
{
    static bool seen;

    /* We play lDirect and lRoom; on the Xbox the HF levels, obstruction and
     * occlusion also filter the voice. Every call in the runs so far sets
     * them to 0; say so the first time the game sets any of them. */
    if (p && !seen && (MEM32(p + 4) || MEM32(p + 12) || MEM32(p + 20) || MEM32(p + 28))) {
        seen = true;
        SDL_Log("dsound: %s sets I3DL2 filtering we do not play: direct HF %d, room HF %d, "
                "obstruction %d (LF %.2f), occlusion %d (LF %.2f)", what, (int32_t)MEM32(p + 4),
                (int32_t)MEM32(p + 12), (int32_t)MEM32(p + 20), fval(MEM32(p + 24)),
                (int32_t)MEM32(p + 28), fval(MEM32(p + 32)));
    }
    if (p)
        TRACE("%s 0x%08x direct %d hf %d room %d hf %d rolloff %.2f obstruction %d %.2f "
              "occlusion %d %.2f", what, obj, (int32_t)MEM32(p), (int32_t)MEM32(p + 4),
              (int32_t)MEM32(p + 8), (int32_t)MEM32(p + 12), fval(MEM32(p + 16)),
              (int32_t)MEM32(p + 20), fval(MEM32(p + 24)), (int32_t)MEM32(p + 28),
              fval(MEM32(p + 32)));
}
/* IDirectSoundBuffer_SetI3DL2Source */
void sub_00191286(void)
{
    int id = voice_of(ARG(0));

    trace_i3dl2_source("buffer SetI3DL2Source", ARG(0), ARG(1));
    /* The levels count only for a 3D buffer: DirectSound's per-bin volumes
     * (0x001938E5) add the source's direct and room levels inside the 3D
     * terms, which a 2D buffer skips. */
    if (ARG(1) && id > 0 && id < MAX_3D && src3d[id].used) {
        src3d[id].direct = (int32_t)MEM32(ARG(1));
        src3d[id].room = (int32_t)MEM32(ARG(1) + 8);
        src3d[id].levels = true;
        source_set(id, ARG(2));
    } else if (ARG(1))
        note_once("the game sets I3DL2 source levels on a 2D buffer (no effect, as on the Xbox)");
    RETURN(12, DS_OK);
}

/* ── Calls Orta needed that are linked in JSRF too ─────────────────────── */


/* ── Warm reboot (src/guest/guest.c) ──────────────────────────────────────
 * From Mad Dash Recomp: the title boots again in place, so every voice and
 * the objects handed to the old boot go. */
void gvr_dsound_reboot(void)
{
    gvr_mixer_drop_voices();
    the_dsound = 0;
    fx_desc = 0;
    memset(src3d, 0, sizeof src3d);
    listener_dirty = env_held = false;
    listener.pos[0] = listener.pos[1] = listener.pos[2] = 0.0f;
    listener.front[0] = 0.0f; listener.front[1] = 0.0f; listener.front[2] = 1.0f;
    listener.top[0] = 0.0f; listener.top[1] = 1.0f; listener.top[2] = 0.0f;
    listener.rolloff = 1.0f;
}

/* Save states (src/hle/savestate.c): the listener and the 3D sources. */
size_t gvr_dsound_state_size(void)
{
    return sizeof listener + sizeof src3d;
}

void gvr_dsound_state_save(void *to)
{
    memcpy(to, &listener, sizeof listener);
    memcpy((char *)to + sizeof listener, src3d, sizeof src3d);
}

void gvr_dsound_state_load(const void *from)
{
    memcpy(&listener, from, sizeof listener);
    memcpy(src3d, (const char *)from + sizeof listener, sizeof src3d);
    listener_dirty = true;      /* worked out again at the next commit */
    env_held = false;
}
