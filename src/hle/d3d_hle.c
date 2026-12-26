/*
 * Direct3D, replaced at its API (in progress).
 *
 * Like DirectSound, the title links the XDK's Direct3D library, which drives
 * the NV2A GPU directly. Its entry points are replaced here one by one.
 *
 * First written for JSRF (XDK 4134, Concept of Love), carried to Orta (XDK
 * 4928, Orta Recomp) and from there here. GunValkyrie is XDK 4134 like
 * JSRF: every hook's address is JSRF's hook mapped by tools/xbe_match.py
 * (functions identical in both XBEs), and where Orta's 4928 differed from
 * 4134 the 4134 form is back (render-state numbering, the one
 * SetVertexShaderConstant, GetBackBuffer, the device's field offsets).
 *
 * Same conventions as dsound_hle.c: __stdcall, arguments at g_esp + 4 + 4n,
 * each function pops exactly what the original's `ret N` did.
 */

#ifdef __ANDROID__
#include "android/android_perf.h"
#endif
#include "recomp_types.h"

#include "config.h"
#include "gfx/renderer.h"
#include "gfx/vsh_spec.h"
#include "gfx/xtex.h"
#include "guest/guest.h"
#include "guest/vsh.h"
#include "xbox_memory_layout.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define HAVE_SSE2 1
#endif

#define D3D_DEVICE_PTR      0x001AC6F0u     /* D3D__pDevice */
/* 4134's device layout (JSRF's; 4928 moved these by 0x124). */
#define DEV_VBLANK_CALLBACK 0x242Cu         /* set by SetVerticalBlankCallback */
#define DEV_BACKBUFFERS     0x207Cu         /* surfaces GetBackBuffer returns, by index (0x0019B9A0) */
#define DEV_ENABLED_LIGHTS  0x0398u         /* LightEnable's list of lights, linked at +0x8C */

/* NTSC: 60000/1001 Hz. */
#define VBLANK_NS 16683333ull

extern recomp_func_t recomp_lookup(uint32_t xbox_va);

static Uint64 epoch;              /* time of vblank 0 */
static SDL_AtomicInt last_called;  /* last vblank whose callback has run */
static uint32_t vblank_data;       /* guest D3DVBLANKDATA */
static int swap_interval = 1;      /* vblanks per Swap; 0 = immediate */

static void note_backbuffers(void);

/* Draw calls since the last fps line: made, drawn, and dropped (no vertex
 * data, an unhandled FVF or a program never created). */
/* Only guest code touches these (draws and Swap), and the guest CPU lock
 * runs it one thread at a time: plain counters. */
static uint32_t draws_called, draws_drawn, draws_dropped;

static uint32_t take(uint32_t *v)
{
    uint32_t t = *v;
    *v = 0;
    return t;
}

/* Call a guest __cdecl function taking one pointer argument. */
static void call_guest_cdecl1(uint32_t fn_va, uint32_t arg)
{
    recomp_func_t fn = recomp_lookup_manual(fn_va);

    if (!fn)
        fn = recomp_lookup(fn_va);
    if (!fn) {
        SDL_Log("d3d: vblank callback 0x%08x has no recompiled function", fn_va);
        return;
    }
    g_esp -= 4;
    MEM32(g_esp) = arg;
    g_esp -= 4;
    MEM32(g_esp) = 0;   /* return address; the callee pops it */
    fn();
    g_esp += 4;         /* __cdecl: the caller pops the argument */
}

/* D3DDevice_BlockUntilVerticalBlank(): no arguments.
 *
 * On the console this waits for the GPU's vblank interrupt, whose handler
 * also runs the title's vertical-blank callback. JSRF paced everything from
 * it (a thread waited here and woke the main thread); Orta's game loop does
 * the same through Swap's presentation interval. So this is the frame clock,
 * and the place a different refresh rate will be decided later. */
/* Sleep until the next vblank on the shared timeline; returns its index.
 * Vblanks fall on one fixed timeline and every waiter wakes at the next one,
 * as on hardware. */
/* GVR_FAST=n: vblanks come n times as often, so a debugging run reaches a
 * point of the game sooner (the game is paced on vblanks; sound and other
 * clocks are not, so timing-sensitive behaviour changes). */
static Uint64 vblank_ns(void)
{
    static Uint64 ns;
    if (!ns) {
        const char *e = getenv("GVR_FAST");
        int n = e ? atoi(e) : 1;
        ns = VBLANK_NS / (Uint64)(n > 1 ? n : 1);
    }
    return ns;
}

/* Where the game thread's time goes, summed over the fps line's period:
 * draws (of which vertex programs and fixed-function vertices), the
 * renderer's frame (of which textures), and waiting for vblank. */
enum { PERF_DRAWS, PERF_VSH, PERF_FVF, PERF_PRESENT, PERF_VBLANK, PERF_LOCK, PERF_COUNT };
static Uint64 perf_ns[PERF_COUNT];

int guest_cpu_yield_begin(void);       /* xboxrecomp, patch 0023 */
void xbox_guest_park_note(uint32_t site);   /* patch 0053: where a save state finds this thread */
#define PARK_VBLANK 0xF0000001u
void guest_cpu_yield_end(int held);

/* GVR_BENCHMARK=1: as fast as the PC goes. The vblank timeline is moved on
 * to the next vblank instead of slept to, so every frame is still one vblank
 * to the game (its logic steps the same way) but frames come as fast as
 * they are made: the game runs faster than real time and its sound and
 * streaming, timed by other clocks, fall out of step. Loading screens wait
 * in real time (wait_vblank_for). For measuring only. */
static bool benchmark(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("GVR_BENCHMARK");
        on = e && atoi(e) != 0;
        if (on)
            SDL_Log("d3d: GVR_BENCHMARK: frames unpaced, the game runs faster than real time");
    }
    return on != 0;
}

static Uint64 skipped_ns;          /* benchmark: vblank time jumped over */

/* Stopped while the options overlay holds the game: vblanks that went on
 * coming had CRI's per-vblank server threads (in JSRF) see the
 * paused mixer's music not advance and drop it. */
static Uint64 vblank_clock(void)
{
    return SDL_GetTicksNS() + skipped_ns - gvr_gfx_paused_ns();
}

/* skip: a frame's own wait (Swap), which benchmark mode moves past instead
 * of sleeping. Other waits stay in real time: loading screens wait for
 * vblanks in a loop while other threads load, and must let them run. */
static Uint64 wait_vblank_for(bool skip)
{
    Uint64 now, index, at;

    if (gvr_gfx_paused()) {     /* no vblank comes while the overlay is open */
        int held;
        xbox_guest_park_note(PARK_VBLANK);
        held = guest_cpu_yield_begin();
        while (gvr_gfx_paused())
            SDL_Delay(5);
        guest_cpu_yield_end(held);
    }
    now = vblank_clock();

    if (!epoch)
        epoch = now;
    if (now < epoch)            /* never before vblank 0 (see current_vblank) */
        now = epoch;
    index = (now - epoch) / vblank_ns() + 1;
    at = epoch + index * vblank_ns();
    if (at > now && skip && benchmark()) {
        skipped_ns += at - now;
    } else if (at > now) {
        /* A kernel wait on the console: the other threads run meanwhile
         * (the guest CPU lock, see guest.c). */
        int held;
        xbox_guest_park_note(PARK_VBLANK);
        held = guest_cpu_yield_begin();
        Uint64 back;
        SDL_DelayPrecise(at - now);
        back = SDL_GetTicksNS();
        guest_cpu_yield_end(held);
        /* Taking the guest CPU back: another guest thread (sound,
         * streaming) may still be running when the vblank comes, and the
         * game waits for it -- counted apart, it was in "vblank wait". */
        perf_ns[PERF_LOCK] += SDL_GetTicksNS() - back;
        perf_ns[PERF_VBLANK] += vblank_clock() - now;   /* same clock as now (benchmark) */
    }
    return index;
}

static Uint64 wait_vblank(void)
{
    return wait_vblank_for(false);
}

/* A clock read before epoch would wrap to a vblank so far ahead that Swap
 * then waits for it for good: count it as vblank 0. */
static Uint64 current_vblank(void)
{
    Uint64 now = vblank_clock();

    return epoch && now > epoch ? (now - epoch) / vblank_ns() : 0;
}

/* The title's vertical-blank callback (SetVerticalBlankCallback), which the
 * console's vblank interrupt runs every vblank, whether anyone waits or not.
 * Nothing interrupts the recompiled code, so it runs from the waits here:
 * once for each vblank since it last ran, as the interrupt would have (a
 * title that counts vblanks with it, as pd1 does, sees them all); more than
 * a second behind, only the latest. Whoever reaches a vblank first runs it.
 * Orta registers no callback. */
static void run_vblank_callbacks(Uint64 index)
{
    for (;;) {
        int prev = SDL_GetAtomicInt(&last_called);
        Uint64 next;
        uint32_t dev, cb;

        if ((Uint64)prev >= index)
            return;
        next = index - (Uint64)prev > 60 ? index : (Uint64)prev + 1;
        if (!SDL_CompareAndSwapAtomicInt(&last_called, prev, (int)next))
            continue;
        dev = MEM32(D3D_DEVICE_PTR);
        cb = dev ? MEM32(dev + DEV_VBLANK_CALLBACK) : 0;
        if (cb) {
            if (!vblank_data)
                vblank_data = xbox_HeapAlloc(12, 4);
            if (vblank_data) {
                MEM32(vblank_data + 0) = (uint32_t)next;   /* VBlank */
                MEM32(vblank_data + 4) = 0;                /* Swap */
                MEM32(vblank_data + 8) = 0;                /* Flags */
                call_guest_cdecl1(cb, vblank_data);
            }
        }
        if (next <= 3 || next % 600 == 0)
            SDL_Log("d3d: vblank %llu", (unsigned long long)next);
    }
}

/* Wait for the next vblank and run what the interrupt would have. Also for
 * a title's own vblank waits (src/pd1/). */
void gvr_d3d_vblank_wait(void)
{
    run_vblank_callbacks(wait_vblank());
    /* Loading screens and movies wait here for seconds without a Swap: keep
     * the window answering (Windows marks it "Not Responding" otherwise). */
    if (!gvr_gfx_pump_events()) {
        SDL_Log("d3d: window closed");
        exit(0);
    }
}

void sub_0019B1D0(void)
{
    gvr_d3d_vblank_wait();
    g_esp += 4;
}

/* Direct3D_CreateDevice(Adapter, DeviceType, hFocusWindow, BehaviorFlags,
 *                       pPresentationParameters, ppDevice)
 *
 * The XDK's own CreateDevice still runs: it builds the device structure the
 * rest of the library and the game's inline code read. We open our window
 * at the back buffer size the game asked for. */
extern void sub_001A1390_gen(void);
void sub_001A1390(void)
{
    uint32_t pp = MEM32(g_esp + 20);
    int w = pp ? (int)MEM32(pp + 0) : 640, h = pp ? (int)MEM32(pp + 4) : 480;

    if (w <= 0 || h <= 0)
        w = 640, h = 480;
    /* FullScreen_PresentationInterval: how many vblanks each Swap waits. */
    if (pp) {
        uint32_t interval = MEM32(pp + 48);
        swap_interval = interval == 0x80000000u ? 0          /* IMMEDIATE */
                      : interval == 0 ? 1                    /* DEFAULT = ONE */
                      : (int)(interval & 0xF);
    }
    SDL_Log("d3d: CreateDevice, back buffer %dx%d, presentation interval %d", w, h, swap_interval);
    if (pp)     /* D3DPRESENT_PARAMETERS: BackBufferFormat +8, MultiSampleType +16, Flags +36 */
        SDL_Log("d3d: back buffer format 0x%x, multisample 0x%x, flags 0x%x", MEM32(pp + 8), MEM32(pp + 16),
                MEM32(pp + 36));
    if (!gvr_gfx_init(w, h)) {
        /* No picture can come: say so rather than leave a black screen
         * with sound (the log has SDL's reasons, "gfx:" lines). */
        char msg[512];
        snprintf(msg, sizeof msg, "The graphics could not start on this device's GPU, so the game cannot "
                 "show anything (%s).\n\nGunValkyrie Recomp needs Vulkan 1.1. The log has the details.", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "GunValkyrie Recomp", msg, NULL);
        exit(1);
    }
    sub_001A1390_gen();
    note_backbuffers();
}

/* D3DDevice_Clear(Count, pRects, Flags, Color, Z, Stencil) */
void sub_0019E250(void)
{
    uint32_t count = MEM32(g_esp + 4), flags = MEM32(g_esp + 12);
    uint32_t color = MEM32(g_esp + 16), zbits = MEM32(g_esp + 20), stencil = MEM32(g_esp + 24);
    float z;

    memcpy(&z, &zbits, sizeof z);
    if (count) {
        static int warned;
        if (!warned++)
            SDL_Log("d3d: Clear with %u rectangles: clearing the whole target for now", count);
    }
    gvr_gfx_clear(flags, color, z, stencil);
    g_eax = 0;
    g_esp += 4 + 24;
}

/* GVR_PEEK=VA:N[,VA:N...] (hex VA, dword count) logs guest memory with the
 * frame-rate line, for bring-up. */
static void peek_guest(void)
{
    const char *e = getenv("GVR_PEEK");
    while (e && *e) {
        char *end;
        uint32_t va = (uint32_t)strtoul(e, &end, 16), n = 1;
        if (*end == ':')
            n = (uint32_t)strtoul(end + 1, &end, 0);
        for (uint32_t i = 0; i < n; i += 8) {
            char line[128];
            int len = SDL_snprintf(line, sizeof line, "peek %08X:", va + i * 4);
            for (uint32_t j = i; j < n && j < i + 8; j++)
                len += SDL_snprintf(line + len, sizeof line - len, " %08X", MEM32(va + j * 4));
            SDL_Log("%s", line);
        }
        e = *end == ',' ? end + 1 : NULL;
    }
}

/* HUD Edges (hud_squeeze): whether the frame is a menu's, not gameplay's;
 * Edges then leaves the sprites in the middle. A menu: a backdrop (a
 * full-screen 2D draw, textured or dark and opaque) in each of the last 20
 * frames, so a brief full-screen flash in play does not count. Swap counts
 * the frames. */
static bool hud_backdrop_frame;
static int hud_frame_draws;         /* draws since the last Swap */

/* Panels (draws over 40 % of the screen wide, or centred ones over 25 %)
 * placed this frame, so what is drawn inside one afterwards goes with it,
 * the latest panel first: the dialogue panel's text and arrow to the edge
 * (the text alone is centred in the box), and a centred box's own pieces
 * stay (the cursor bracket on NO in "Return to the title screen?" went out
 * to the right by its own middle; the pause menu's box, 37 % wide, opened
 * over the dialogue panel, lost its cursor to the panel). Cleared at
 * Swap. */
#define HUD_PANELS 8
static struct { float box[4], side; } hud_panels[HUD_PANELS];
static int hud_panel_count;
static bool hud_menu_panels;        /* a full-height panel drawn this frame: a menu screen */
static int hud_dark_frame = -1, hud_dark_before = -1;  /* a dark full-screen sprite's alpha, -1: none */
static int hud_backdrop_run;        /* frames in a row with a backdrop, to the last Swap */
static char hud_menu_why[96];       /* the last backdrop, for the log */

static bool hud_menu(void)
{
    return hud_backdrop_run >= 20;
}

/* Whether Edges moves this draw. In a menu, the draws before its backdrop
 * in the frame are the play screen under it, and only what comes after it
 * is the menu's. (The map's dimming, a black quad at alpha 0xC0 over the
 * HUD, is no backdrop now; see hud_squeeze.) */
static bool hud_edges_here(void)
{
    return hud_backdrop_run < 20 || !hud_backdrop_frame;
}

/* The log says when Edges stops and starts moving the HUD (at most 40
 * lines a run), and what stopped it. At Swap, for the next frame. */
static void hud_menu_log(void)
{
    static bool was;
    static int n;
    bool now = hud_menu();

    if (now == was || !gvr_settings_get()->hud_edges || !gvr_widescreen_drawn())
        return;
    was = now;
    if (n++ < 40)
        SDL_Log("widescreen: HUD Edges %s at frame %llu%s%s", now ? "off" : "on",
                (unsigned long long)gvr_gfx_frame_count(), now ? ": " : "", now ? hud_menu_why : "");
}

/* D3DDevice_Swap(Flags): the end of a frame. Like the console, it shows the
 * frame at a vblank, waiting for as many as the presentation interval asks
 * since the previous one. */
void sub_0019F030(void)
{
    static Uint64 last_vblank;
    uint64_t n;

    gvr_savestate_frame();      /* F5/F9: save or load a state, here first */
    gvr_widescreen_frame();     /* the aspect setting changed between 16:9 and 21:9 */
    gvr_cheats_frame();
    hud_backdrop_run = hud_backdrop_frame ? hud_backdrop_run + 1 : 0;
    hud_backdrop_frame = false;
    hud_panel_count = 0;
    hud_frame_draws = 0;
    hud_menu_panels = false;
    hud_dark_before = hud_dark_frame;
    hud_dark_frame = -1;
    hud_menu_log();
#ifdef __ANDROID__
    static Uint64 worked_from;          /* the last frame's end of waiting */
    {
        Uint64 t = SDL_GetTicksNS();
        if (worked_from)
            gvr_android_perf_frame(t - worked_from);    /* the frame's working time */
    }
#endif
    /* The frame goes to the screen as soon as it is finished, stamped with
     * the vblank it is for, and the game waits for that vblank after: on
     * the console the flip happens at the vblank, the frame already drawn.
     * Handed over only after the wait, a frame reached the main thread at
     * the vblank and was then drawn and queued for the display's next
     * refresh: up to a refresh more between the game reading the pad and
     * the picture. */
    if (swap_interval > 0 && epoch && !benchmark()) {
        Uint64 target = last_vblank + (Uint64)swap_interval, now_v = current_vblank();
        if (now_v > target)
            target = now_v;     /* late: the vblank the wait below will return at once */
        gvr_gfx_set_frame_time(epoch + target * vblank_ns() + gvr_gfx_paused_ns());   /* real time */
    }
    {
        Uint64 t = SDL_GetTicksNS();
        bool open = gvr_gfx_present();
        perf_ns[PERF_PRESENT] += SDL_GetTicksNS() - t;
        if (!open) {
            SDL_Log("d3d: window closed");
            exit(0);
        }
    }
    if (swap_interval > 0) {
        while (current_vblank() < last_vblank + (Uint64)swap_interval)
            wait_vblank_for(true);
        last_vblank = current_vblank();
    }
#ifdef __ANDROID__
    worked_from = SDL_GetTicksNS();
#endif
    n = gvr_gfx_frame_count();
    {
        /* GVR_STALL=FRAME:MS stalls the game thread once, for testing how the
         * title copes with the host pausing it (window moves, disk). */
        const char *st = getenv("GVR_STALL");
        if (st && (Uint64)strtoull(st, NULL, 10) == n && strchr(st, ':')) {
            SDL_Log("d3d: stalling %s ms at frame %llu", strchr(st, ':') + 1, (unsigned long long)n);
            SDL_Delay((Uint32)atoi(strchr(st, ':') + 1));
        }
    }
    if (n <= 3)
        SDL_Log("d3d: Swap, frame %llu", (unsigned long long)n);
    {
        /* Measured frame rate, in vblanks per frame, every 5 seconds. */
        static Uint64 t0, f0, v0;
        Uint64 now = SDL_GetTicksNS();
        if (!t0)
            t0 = now, f0 = n, v0 = current_vblank();
        else if (now - t0 >= 5 * SDL_NS_PER_SECOND) {
            double fps = (double)(n - f0) * SDL_NS_PER_SECOND / (double)(now - t0);
            SDL_Log("d3d: %.2f fps (%.2f vblanks per frame), frame %llu; draws %d, drawn %d, dropped %d", fps,
                    (double)(current_vblank() - v0) / (double)(n - f0), (unsigned long long)n,
                    take(&draws_called), take(&draws_drawn), take(&draws_dropped));
            {
                double k = 1e-6 * SDL_NS_PER_SECOND / (double)(now - t0);   /* ns -> ms per second */
                Uint64 tex = gvr_gfx_take_texture_ns();
                uint32_t made;
                Uint64 pipe = gvr_gfx_take_pipeline_ns(&made);
                Uint64 gpu = gvr_gfx_take_swap_wait_ns();
                Uint64 known = perf_ns[PERF_DRAWS] + perf_ns[PERF_PRESENT] + perf_ns[PERF_VBLANK];
                Uint64 span = now - t0;
                SDL_Log("d3d: ms per second: draws %.0f (vertex programs %.0f, fixed-function vertices %.0f), "
                        "renderer %.0f (textures %.0f, new pipelines %.0f, waiting for the GPU %.0f), vblank wait %.0f "
                        "(of it waiting for other game threads %.0f), the rest (game code) %.0f",
                        perf_ns[PERF_DRAWS] * k, perf_ns[PERF_VSH] * k, perf_ns[PERF_FVF] * k,
                        perf_ns[PERF_PRESENT] * k, tex * k, pipe * k, gpu * k, perf_ns[PERF_VBLANK] * k,
                        perf_ns[PERF_LOCK] * k,
                        span > known ? (span - known) * k : 0.0);
                if (made)
                    SDL_Log("d3d: %u new pipelines made in the last %.1f s", made, (double)span / 1e9);
                {
                    uint32_t own, interp, pm, pf, pp, bgp;
                    double pms, bgms;
                    gvr_gfx_take_vsh_counts(&own, &interp, &bgp, &bgms);
                    gvr_vsh_spec_counts(&pm, &pf, &pp, &pms);
                    if (own || interp || bgp)
                        SDL_Log("d3d: GPU vertex program draws: %u on their own shaders, %u interpreted; "
                                "programs made %u (%u failed, %u to come), %.0f ms in all; "
                                "%u of their pipelines made in the background (%.0f ms)",
                                own, interp, pm, pf, pp, pms, bgp, bgms);
                }
                {
                    uint32_t pc[4], drawn, dropped;
                    double fr = (double)(n - f0);
                    gvr_gfx_take_pass_counts(pc);
                    gvr_gfx_take_frame_counts(&drawn, &dropped);
                    if (fr > 0)
                        SDL_Log("d3d: per frame: %.1f render passes, %.1f multisample seeds, %.1f snapshots, "
                                "%.1f copies; on screen %.1f fps, %u frames not drawn",
                                pc[0] / fr, pc[1] / fr, pc[2] / fr, pc[3] / fr,
                                drawn * 1e9 / (double)(now - t0), dropped);
                }
                memset(perf_ns, 0, sizeof perf_ns);
            }
            t0 = now, f0 = n, v0 = current_vblank();
            peek_guest();
        }
    }
    g_eax = 0;
    g_esp += 4 + 4;
}

/* D3D8 CDevice::KickOff (thiscall, the device in ecx): hand the push buffer
 * written so far to the GPU. Before writing DMA PUT it asks the frame
 * buffer interface to flush (sets 0x10000 in NV2A 0x100410) and spins until
 * the GPU clears the bit -- here, until xboxrecomp's register thread gets
 * round to it, which cost the game thread most of a core in spinning. No
 * GPU reads this push buffer (our renderer draws from the D3D calls), so the
 * flush is done as soon as asked: the same writes, without the wait. The
 * rare path (device flag 0x2000) and the library's synchronous mode
 * (0x001A95D0, waiting for IsBusy) stay the original code. 4134's layout:
 * DMA registers at device +0x2264, PUT masked to 26 bits (4928: +0x23BC,
 * 28 bits). */
extern void sub_0019DD00_gen(void);
void sub_0019DD00(void)
{
    uint32_t dev = g_ecx, put;

    if ((MEM32(dev + 8) & 0x2000) || MEM32(0x001A95D0u)) {
        sub_0019DD00_gen();
        return;
    }
    put = (MEM32(dev + 8) & 4) ? MEM32(dev + 0x35C) : MEM32(dev);
    MEM32(MEM32(dev + 0x2264) + 0x40) = put & 0x03FFFFFFu;     /* DMA PUT */
    MEM32(dev + 0x2C) = put;
    g_eax = 0;              /* registers as the original leaves them */
    g_ecx = dev;
    g_edx = put & 0x03FFFFFFu;
    g_esp += 4;
}

/* D3D_BlockOnTime(Time, Flags): every GPU wait in the library comes here
 * ("has the GPU got past push-buffer time T yet?"). Our renderer copies what
 * it needs at draw time and presents synchronously, so the GPU is never
 * behind: the answer is always yes. */
void sub_0019DEA0(void)
{
    g_esp += 4 + 8;
}

/* Tracing hook for the generated entry hooks in d3d_calltrace.c.
 * GVR_D3D_TRACE=first-last logs every Direct3D call made during those frames
 * (GVR_D3D_TRACE=1 means frames 0-2): name, stack arguments, ecx and edx
 * (some XDK functions are __fastcall). */
void d3d_trace_call(uint32_t va, const char *name, int args)
{
    static int parsed;
    static uint64_t first, last;
    uint64_t frame;
    char line[512];
    int len;

    if (!parsed) {
        const char *v = getenv("GVR_D3D_TRACE");
        parsed = 1;
        if (v && *v && *v != '0') {
            parsed = 2;
            first = 0, last = 2;
            if (strchr(v, '-'))
                first = strtoull(v, NULL, 10), last = strtoull(strchr(v, '-') + 1, NULL, 10);
        }
    }
    if (parsed != 2)
        return;
    frame = gvr_gfx_frame_count();
    if (frame < first || frame > last)
        return;
    len = snprintf(line, sizeof line, "d3d %llu: %s(", (unsigned long long)frame, name);
    for (int i = 0; i < args && len < (int)sizeof line - 16; i++)
        len += snprintf(line + len, sizeof line - (size_t)len, "%s0x%x", i ? ", " : "", MEM32(g_esp + 4 + 4 * i));
    snprintf(line + len, sizeof line - (size_t)len, ") ecx=0x%x edx=0x%x [0x%08x] from 0x%08x", g_ecx, g_edx, va,
             MEM32(g_esp));
    SDL_Log("%s", line);
}

/* ── State capture ────────────────────────────────────────────────────────
 * The XDK's own setters still run (wrapped below), so the library's
 * bookkeeping and its state tables stay exactly as on the console; we only
 * note what each draw needs. Render and texture-stage states are read from
 * the library's tables at draw time (D3D__RenderState, D3D__TextureState),
 * which also covers the game's inline writes to them. */

#define RS_BASE 0x001A97E0u   /* D3D__RenderState[] */
#define TS_BASE 0x001A95E0u   /* D3D__TextureState[4][32] */
#define RS(i)    MEM32(RS_BASE + 4u * (i))
#define TS(s, i) MEM32(TS_BASE + 128u * (s) + 4u * (i))

/* D3DRENDERSTATETYPE (XDK 4134), as far as used here.
 *
 * Simple states (57-81) as in every XDK; 4928 adds DEPTHCLIPCONTROL 82,
 * STIPPLEENABLE 83 and 8 unused after them, so 4134's deferred states are
 * 4928's - 10 (FOGENABLE 82) and its complex states 4928's - 19. Each slot
 * here was checked against the D3D__RenderState address its setter writes
 * (FogColor 119, PSTextureModes 117, ZEnable 124, StencilEnable 125,
 * StencilFail 126, FrontFace 127, CullMode 128, TextureFactor 129) or
 * against the defaults in the table (POINTSIZE 106 = 1.0). */
enum {
    RS_ZFUNC = 57, RS_ALPHAFUNC = 58, RS_ALPHABLENDENABLE = 59, RS_ALPHATESTENABLE = 60,
    RS_ALPHAREF = 61, RS_SRCBLEND = 62, RS_DESTBLEND = 63, RS_ZWRITEENABLE = 64,
    RS_COLORWRITEENABLE = 67, RS_STENCILZFAIL = 68, RS_STENCILPASS = 69, RS_STENCILFUNC = 70,
    RS_STENCILREF = 71, RS_STENCILMASK = 72, RS_STENCILWRITEMASK = 73, RS_BLENDOP = 74,
    RS_POLYGONOFFSETZSLOPESCALE = 77, RS_POLYGONOFFSETZOFFSET = 78, RS_SOLIDOFFSETENABLE = 81,
    RS_FOGENABLE = 82, RS_FOGTABLEMODE = 83, RS_FOGSTART = 84, RS_FOGEND = 85, RS_FOGDENSITY = 86,
    RS_LIGHTING = 92, RS_SPECULARENABLE = 93, RS_LOCALVIEWER = 94, RS_COLORVERTEX = 95,
    RS_SPECULARMATERIALSOURCE = 100, RS_DIFFUSEMATERIALSOURCE = 101,
    RS_AMBIENTMATERIALSOURCE = 102, RS_EMISSIVEMATERIALSOURCE = 103, RS_AMBIENT = 105,
    RS_POINTSIZE = 106, RS_POINTSIZE_MIN = 107, RS_POINTSPRITEENABLE = 108,
    RS_POINTSCALEENABLE = 109, RS_POINTSCALE_A = 110, RS_POINTSIZE_MAX = 113,
    RS_FOGCOLOR = 119,
    RS_ZENABLE = 124, RS_STENCILENABLE = 125, RS_STENCILFAIL = 126, RS_CULLMODE = 128,
    RS_TEXTUREFACTOR = 129,
    RS_SHADOWFUNC = 137,    /* SetRenderState_ShadowFunc (0x0019CA60) writes RS_BASE + 4*137 */
};
/* D3DDevice_SetRenderState_Simple(method in ecx, value in edx): writes one
 * NV2A method to the push buffer. The XDK's inline SetRenderState stores the
 * value in D3D__RenderState before calling it, but a game's renderer may
 * call it directly (JSRF's did in 62 places, Orta's renderer object too),
 * so the table we read at draw time never saw those states: blending stayed
 * off and text boxes came out opaque. Record the value under the state
 * whose method it is, from the XDK's own encode table (indexed by state;
 * simple states 57-81 in 4134, whose values are the NV2A ones; the same
 * bytes as JSRF's 0x001C4248). */
#define RS_ENCODE 0x001B52C8u
void sub_0019C850_enter(void)
{
    static uint32_t method[81 + 1];
    static bool ready;

    d3d_trace_call(0x0019C850u, "D3DDevice_SetRenderState_Simple", 0);
    if (!ready) {
        for (int i = 57; i <= 81; i++)
            method[i] = MEM32(RS_ENCODE + 4u * (uint32_t)i);
        ready = true;
    }
    for (int i = 57; i <= 81; i++)
        if (method[i] == g_ecx) {
            RS(i) = g_edx;
            return;
        }
}

/* D3DTEXTURESTAGESTATETYPE: as in 4134 (SetTextureState_TexCoordIndex,
 * 0x0019CF80, writes index 28; 4928 likewise). */
enum {
    TSS_ADDRESSU = 0, TSS_ADDRESSV = 1, TSS_MAGFILTER = 3, TSS_MINFILTER = 4, TSS_MIPFILTER = 5,
    TSS_COLORSIGN = 10, TSS_COLOROP = 12, TSS_COLORARG0 = 13, TSS_COLORARG1 = 14, TSS_COLORARG2 = 15,
    TSS_ALPHAOP = 16, TSS_ALPHAARG0 = 17, TSS_ALPHAARG1 = 18, TSS_ALPHAARG2 = 19,
    TSS_RESULTARG = 20, TSS_TEXTURETRANSFORMFLAGS = 21, TSS_BUMPENVMAT00 = 22,
    TSS_TEXCOORDINDEX = 28,
};
/* D3DTRANSFORMSTATETYPE on the Xbox: VIEW 0, PROJECTION 1, TEXTURE0-3 2-5,
 * WORLD 6, WORLD1-3 7-9. */
enum { TS_VIEW = 0, TS_PROJECTION = 1, TS_TEXTURE0 = 2, TS_WORLD = 6, TS_COUNT = 10 };

static struct {
    uint32_t tex[4];
    uint32_t vb, stride;          /* stream 0 */
    uint32_t vbs[16], strides[16];
    uint32_t ib, base_vertex;
    uint32_t vshader;
    uint32_t pshader;             /* SetPixelShader handle; 0 = fixed function */
    float    mat[TS_COUNT][16];
    float    material[4][4];      /* D3DMATERIAL8: diffuse, ambient, specular, emissive */
    float    power;
    bool     have_viewport;
    uint32_t vp_x, vp_y, vp_w, vp_h;
    float    vp_minz, vp_maxz;
} st;

static void ident(float *m)
{
    memset(m, 0, 16 * sizeof *m);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static void state_init(void)
{
    static bool done;
    if (done)
        return;
    done = true;
    for (int i = 0; i < TS_COUNT; i++)
        ident(st.mat[i]);
}

#define WRAP_BEGIN(n) uint32_t a[n]; for (int i_ = 0; i_ < (n); i_++) a[i_] = MEM32(g_esp + 4 + 4 * i_)

/* ── Render targets ───────────────────────────────────────────────────────
 * The back and front buffers are surface objects the library creates in
 * CreateDevice and sets as the target before the game asks for them (kept
 * in the device, at DEV_BACKBUFFERS), plus whatever GetBackBuffer hands
 * out. Our Swap never rotates
 * buffers, so they stay put. Any other surface set as a target is drawn on
 * the GPU (see gvr_gfx_set_target). D3DSurface: Common, Data +4, Lock +8,
 * Format +0xC, Size +0x10, Parent +0x14. */

#define MAX_BACKBUFFERS 8
static uint32_t backbuffers[MAX_BACKBUFFERS];
static int nbackbuffers;
static gvr_surface cur_rt;                           /* data 0: back buffer */
static uint32_t cur_zformat;                         /* D3DFORMAT of the depth surface */

static void note_backbuffer(uint32_t surf)
{
    if (!surf)
        return;
    for (int i = 0; i < nbackbuffers; i++)
        if (backbuffers[i] == surf)
            return;
    if (nbackbuffers < MAX_BACKBUFFERS) {
        backbuffers[nbackbuffers++] = surf;
        SDL_Log("d3d: back buffer %d: surface 0x%08x data 0x%08x", nbackbuffers - 1, surf, MEM32(surf + 4));
    }
}

/* After CreateDevice: the buffers it made. CreateDevice also set the back
 * buffer as the target, through our SetRenderTarget, before it was known
 * to be one; re-resolve the target now. */
static void note_backbuffers(void)
{
    uint32_t dev = MEM32(D3D_DEVICE_PTR);
    for (uint32_t i = 0; dev && i < 3; i++)
        note_backbuffer(MEM32(dev + DEV_BACKBUFFERS + 4 * i));
    for (int i = 0; cur_rt.data && i < nbackbuffers; i++)
        if (MEM32(backbuffers[i] + 4) == cur_rt.data) {
            memset(&cur_rt, 0, sizeof cur_rt);
            gvr_gfx_set_target(&cur_rt);
            break;
        }
}

static void target_size(int *w, int *h)
{
    gvr_gfx_surface_size(&cur_rt, w, h);
}

/* The game's own render targets (their data), so a draw that reads one
 * is known for a picture the game made, not one it loaded. */
#define RENDER_TARGETS_MAX 16
static uint32_t render_targets[RENDER_TARGETS_MAX];
static int render_target_count;

static void note_render_target(uint32_t data)
{
    for (int i = 0; i < render_target_count; i++)
        if (render_targets[i] == data)
            return;
    if (render_target_count < RENDER_TARGETS_MAX)
        render_targets[render_target_count++] = data;
}

static bool is_render_target(uint32_t data)
{
    for (int i = 0; data && i < render_target_count; i++)
        if (render_targets[i] == data)
            return true;
    return false;
}

static gvr_surface surface_of(uint32_t surf)
{
    gvr_surface s = { 0, 0, 0 };

    if (!surf)
        return s;
    for (int i = 0; i < nbackbuffers; i++)
        if (backbuffers[i] == surf || MEM32(backbuffers[i] + 4) == MEM32(surf + 4))
            return s;
    s.data = MEM32(surf + 4);
    s.format_word = MEM32(surf + 0xC);
    s.size_word = MEM32(surf + 0x10);
    return s;
}

/* D3DDevice_GetBackBuffer(BackBuffer, Type, ppBackBuffer): 4134 stores the
 * surface through the pointer (4928's GetBackBuffer2 returns it). */
extern void sub_0019B9A0_gen(void);
void sub_0019B9A0(void)
{
    uint32_t pp = MEM32(g_esp + 12);
    sub_0019B9A0_gen();
    if (pp)
        note_backbuffer(MEM32(pp));
}

/* D3DDevice_SetRenderTarget(pRenderTarget, pNewZStencil). NULL keeps the
 * current color target; the depth surface goes to the renderer each time,
 * since a depth-only pass is keyed by it (a shadow map). */
extern void sub_0019B470_gen(void);
void sub_0019B470(void)
{
    WRAP_BEGIN(2);
    {
        gvr_surface z = surface_of(a[1]);
        gvr_gfx_set_depth(&z);
        cur_zformat = a[1] ? (z.format_word >> 8) & 0xFF : 0;
    }
    if (a[0])
        cur_rt = surface_of(a[0]);
    if (cur_rt.data)
        note_render_target(cur_rt.data);
    gvr_gfx_set_target(&cur_rt);
    if (getenv("GVR_D3D_TRACE"))
        SDL_Log("d3d: SetRenderTarget 0x%08x data 0x%08x format 0x%08x size 0x%08x, depth 0x%08x",
                a[0], cur_rt.data, cur_rt.format_word, cur_rt.size_word, a[1] ? MEM32(a[1] + 4) : 0);
    sub_0019B470_gen();     /* also resets the viewport to the target */
}

/* D3DDevice_CopyRects(pSourceSurface, pSourceRectsArray, cRects,
 *                     pDestinationSurface, pDestPointsArray): RECTs are
 * {left, top, right, bottom}, POINTs {x, y}; no stretching. */
extern void sub_0019BB40_gen(void);
void sub_0019BB40(void)
{
    gvr_surface src, dst;
    uint32_t n;

    WRAP_BEGIN(5);
    src = surface_of(a[0]);
    dst = surface_of(a[3]);
    n = a[1] ? a[2] : 1;
    for (uint32_t i = 0; i < n && i < 64; i++) {
        int x = 0, y = 0, w, h, dx, dy;
        if (a[1]) {
            uint32_t r = a[1] + 16 * i;
            x = (int)MEM32(r);
            y = (int)MEM32(r + 4);
            w = (int)MEM32(r + 8) - x;
            h = (int)MEM32(r + 12) - y;
        } else {
            gvr_gfx_surface_size(&src, &w, &h);
        }
        dx = a[4] ? (int)MEM32(a[4] + 8 * i) : x;
        dy = a[4] ? (int)MEM32(a[4] + 8 * i + 4) : y;
        if (getenv("GVR_D3D_TRACE"))
            SDL_Log("d3d: CopyRects 0x%08x -> 0x%08x (%d,%d %dx%d) at %d,%d",
                    src.data, dst.data, x, y, w, h, dx, dy);
        gvr_gfx_copy_rect(&src, &dst, x, y, w, h, dx, dy);
    }
    sub_0019BB40_gen();
}

/* ── Fixed-function lighting state ─────────────────────────────────────── */

static void unpack_d3dcolor(uint32_t c, float out[4]);
static uint32_t pack_color(const float *c);

/* D3DDevice_SetMaterial(pMaterial) */
extern void sub_0019B120_gen(void);
void sub_0019B120(void)
{
    WRAP_BEGIN(1);
    sub_0019B120_gen();
    if (a[0]) {
        for (int i = 0; i < 16; i++) {
            uint32_t v = MEM32(a[0] + 4 * i);
            memcpy(&st.material[i / 4][i % 4], &v, 4);
        }
        {
            uint32_t v = MEM32(a[0] + 64);
            memcpy(&st.power, &v, 4);
        }
    }
}

/* D3DDevice_LightEnable(Index, bEnable) */
extern void sub_0019C160_gen(void);
void sub_0019C160(void)
{
    WRAP_BEGIN(2);
    {   /* GVR_LIGHT_TRACE=1: log each call with the code addresses on the
         * stack above it (the callers), to see who switches lights. */
        static int trace = -1;
        if (trace < 0)
            trace = getenv("GVR_LIGHT_TRACE") != NULL;
        if (trace) {
            char line[256];
            int len = SDL_snprintf(line, sizeof line, "light: frame %llu LightEnable(%u, %u) from",
                                   (unsigned long long)gvr_gfx_frame_count(), a[0], a[1]);
            for (uint32_t k = 0, found = 0; k < 64 && found < 6 && len < 220; k++) {
                uint32_t w = MEM32(g_esp + 4 * k);
                if (w >= 0x00011000u && w < 0x0018FA10u) {   /* game code */
                    len += SDL_snprintf(line + len, sizeof line - len, " %08x", w);
                    found++;
                }
            }
            SDL_Log("%s", line);
        }
    }
    sub_0019C160_gen();
}

/* The lights switched on, as the device keeps them: LightEnable links each
 * one into a list (any index; Orta uses 0-9 and 33-35), and each entry
 * starts with the D3DLIGHT8 SetLight stored. Like the library's upload, at
 * most 8. Returns how many were written to out. */
static int enabled_lights(uint32_t out[8])
{
    uint32_t dev = MEM32(D3D_DEVICE_PTR), l;
    int n = 0;

    if (!dev)
        return 0;
    for (l = MEM32(dev + DEV_ENABLED_LIGHTS); l && n < 8; l = MEM32(l + 0x8C))
        out[n++] = l;
    return n;
}

static float lf(uint32_t bits)
{
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

/* For specular highlights: the eye in world space, and camera space's
 * (0, 0, -1), towards the viewer, in world space (unit), from the view
 * matrix (row vectors: camera = world x V). */
static void viewer_of(float eye[3], float to_viewer[3])
{
    const float *v = st.mat[TS_VIEW];
    /* the 3x3 part's inverse, by cofactors (any scale in it allowed) */
    float a = v[0], b = v[1], c = v[2], d = v[4], e = v[5], f = v[6], g = v[8], h = v[9], k = v[10];
    float ca = e * k - f * h, cb = f * g - d * k, cc = d * h - e * g;
    float det = a * ca + b * cb + c * cc, len;
    float inv[9] = { ca, c * h - b * k, b * f - c * e,
                     cb, a * k - c * g, c * d - a * f,
                     cc, b * g - a * h, a * e - b * d };

    if (det == 0.0f) {
        eye[0] = eye[1] = eye[2] = 0.0f;
        to_viewer[0] = to_viewer[1] = 0.0f;
        to_viewer[2] = -1.0f;
        return;
    }
    for (int i = 0; i < 9; i++)
        inv[i] /= det;
    /* world = (camera - t) x R^-1; the eye is camera 0 */
    for (int col = 0; col < 3; col++) {
        eye[col] = -(v[12] * inv[col] + v[13] * inv[3 + col] + v[14] * inv[6 + col]);
        to_viewer[col] = -inv[6 + col];
    }
    len = sqrtf(to_viewer[0] * to_viewer[0] + to_viewer[1] * to_viewer[1] + to_viewer[2] * to_viewer[2]);
    for (int col = 0; col < 3 && len > 0.0f; col++)
        to_viewer[col] /= len;
}

/* Direct3D fixed-function lighting for one vertex, world-space position p
 * and normal n (unit, or zero without normals): emissive + global ambient
 * x ambient + per light (ambient + diffuse N.L) x attenuation, with
 * material colors taken from the vertex where the material sources say
 * so. Returns a D3DCOLOR. With SPECULARENABLE, *spec gets the specular
 * colour (alpha 0): per light where N.L > 0, specular x (N.H)^power x
 * attenuation, H halfway between the light and the viewer -- the eye with
 * LOCALVIEWER, else the camera's own direction (as shaders/fvf.vert). */
static uint32_t light_vertex(const float p[3], const float n[3], uint32_t vdiffuse, uint32_t vspecular,
                             bool has_diffuse, bool has_specular, const uint32_t *lights, int nlights,
                             uint32_t *spec)
{
    float so[4] = { 0, 0, 0, 0 }, tv[3], eye[3];
    bool sp = RS(RS_SPECULARENABLE) != 0;
    float mat[4][4], amb[4], out[4];
    bool cv = RS(RS_COLORVERTEX) != 0;
    static const int src_rs[4] = { RS_DIFFUSEMATERIALSOURCE, RS_AMBIENTMATERIALSOURCE,
                                   RS_SPECULARMATERIALSOURCE, RS_EMISSIVEMATERIALSOURCE };

    memcpy(mat, st.material, sizeof mat);
    for (int k = 0; k < 4; k++) {
        uint32_t src = RS(src_rs[k]);   /* D3DMCS_MATERIAL 0, COLOR1 1, COLOR2 2 */
        if (cv && src == 1 && has_diffuse)
            unpack_d3dcolor(vdiffuse, mat[k]);
        else if (cv && src == 2 && has_specular)
            unpack_d3dcolor(vspecular, mat[k]);
    }
    unpack_d3dcolor(RS(RS_AMBIENT), amb);
    for (int c = 0; c < 3; c++)
        out[c] = mat[3][c] + amb[c] * mat[1][c];
    if (sp) {
        viewer_of(eye, tv);
        if (RS(RS_LOCALVIEWER)) {
            float d[3], dl = 0;
            for (int c = 0; c < 3; c++) {
                d[c] = eye[c] - p[c];
                dl += d[c] * d[c];
            }
            dl = sqrtf(dl);
            for (int c = 0; c < 3; c++)
                tv[c] = dl > 0 ? d[c] / dl : d[c];
        }
    }
    for (int i = 0; i < nlights; i++) {
        uint32_t L[26], type;
        float ldir[3], att = 1.0f, ndotl;

        for (int k = 0; k < 26; k++)
            L[k] = MEM32(lights[i] + 4 * k);
        type = L[0];
        /* D3DLIGHT8 in words: Type 0, Diffuse 1-4, Specular 5-8, Ambient 9-12,
         * Position 13-15, Direction 16-18, Range 19, Falloff 20,
         * Attenuation0-2 21-23, Theta 24, Phi 25. */
        if (type == 3) {                          /* directional */
            /* The library normalizes it on upload (Orta's 0x002B8055). */
            float len = 0;
            for (int c = 0; c < 3; c++) {
                ldir[c] = -lf(L[16 + c]);
                len += ldir[c] * ldir[c];
            }
            len = sqrtf(len);
            if (len > 0)
                for (int c = 0; c < 3; c++)
                    ldir[c] /= len;
        } else {                                  /* point, spot */
            float d2 = 0, d, range = lf(L[19]);
            for (int c = 0; c < 3; c++) {
                ldir[c] = lf(L[13 + c]) - p[c];
                d2 += ldir[c] * ldir[c];
            }
            d = sqrtf(d2);
            if (range > 0 && d > range)
                continue;
            if (d > 0)
                for (int c = 0; c < 3; c++)
                    ldir[c] /= d;
            att = lf(L[21]) + lf(L[22]) * d + lf(L[23]) * d2;
            att = att > 0 ? 1.0f / att : 1.0f;
            if (type == 2) {                      /* spot: inner and outer cone */
                float dl = sqrtf(lf(L[16]) * lf(L[16]) + lf(L[17]) * lf(L[17]) + lf(L[18]) * lf(L[18]));
                float rho = 0, ct = cosf(lf(L[24]) * 0.5f), cp = cosf(lf(L[25]) * 0.5f);
                for (int c = 0; c < 3 && dl > 0; c++)
                    rho -= ldir[c] * lf(L[16 + c]) / dl;
                if (rho <= cp)
                    att = 0;
                else if (rho < ct && ct > cp)
                    att *= powf((rho - cp) / (ct - cp), lf(L[20]));
            }
        }
        ndotl = n[0] * ldir[0] + n[1] * ldir[1] + n[2] * ldir[2];
        if (ndotl < 0)
            ndotl = 0;
        for (int c = 0; c < 3; c++)
            out[c] += att * (lf(L[9 + c]) * mat[1][c] + ndotl * lf(L[1 + c]) * mat[0][c]);
        if (sp && ndotl > 0) {
            float h[3], hl = 0, ndoth = 0;
            for (int c = 0; c < 3; c++) {
                h[c] = ldir[c] + tv[c];
                hl += h[c] * h[c];
            }
            hl = sqrtf(hl);
            if (hl > 0)
                ndoth = (n[0] * h[0] + n[1] * h[1] + n[2] * h[2]) / hl;
            if (ndoth > 0) {
                float k = att * powf(ndoth, st.power);
                for (int c = 0; c < 3; c++)
                    so[c] += k * lf(L[5 + c]) * mat[2][c];
            }
        }
    }
    out[3] = mat[0][3];
    *spec = sp ? pack_color(so) : 0;
    return pack_color(out);
}

/* D3DDevice_SetTexture(Stage, pTexture) */
extern void sub_0019C290_gen(void);
void sub_0019C290(void)
{
    WRAP_BEGIN(2);
    sub_0019C290_gen();
    if (a[0] < 4)
        st.tex[a[0]] = a[1];
}

/* D3DDevice_SetStreamSource(StreamNumber, pStreamData, Stride) */
extern void sub_0019FE80_gen(void);
void sub_0019FE80(void)
{
    WRAP_BEGIN(3);
    sub_0019FE80_gen();
    if (a[0] < 16) {
        st.vbs[a[0]] = a[1];
        st.strides[a[0]] = a[2];
    }
    if (a[0] == 0) {
        st.vb = a[1];
        st.stride = a[2];
    }
}

/* ── Vertex shader programs ───────────────────────────────────────────────
 * Programs are captured when created, keyed by handle, and run on the CPU
 * (src/guest/vsh.c). The constant file is our copy of what the game sent:
 * 4134 has one setter, SetVertexShaderConstant (stdcall Register,
 * pConstantData, ConstantCount), and NV2A slot = D3D register + 96.
 * (Orta's 4928 has three register-call forms and a pure device that skips
 * the library's own copy.) It is read at each draw. */

static uint32_t vsh_shadow[GVR_VSH_CONSTANTS * 4];
#define VSH_SHADOW_PTR ((const void *)vsh_shadow)

static float vconst[GVR_VSH_CONSTANTS][4];

static void shadow_constants(uint32_t slot, uint32_t src, uint32_t dwords)
{
    if (slot >= GVR_VSH_CONSTANTS || !src)
        return;
    if (dwords > (GVR_VSH_CONSTANTS - slot) * 4)
        dwords = (GVR_VSH_CONSTANTS - slot) * 4;
    for (uint32_t i = 0; i < dwords; i++)
        vsh_shadow[4 * slot + i] = MEM32(src + 4 * i);
}

/* D3DDevice_SetVertexShaderConstant(Register, pConstantData, ConstantCount) */
extern void sub_001A03A0_gen(void);
void sub_001A03A0(void)
{
    WRAP_BEGIN(3);
    if ((int32_t)a[0] >= -96 && (int32_t)a[0] < 96)
        shadow_constants((uint32_t)((int32_t)a[0] + 96), a[1], a[2] * 4);
    sub_001A03A0_gen();
}

/* D3DDevice_SetShaderConstantMode(Mode): the 96-constant mode loads its
 * fixed constants (slots 60-62, from a table in the library) straight into
 * the push buffer. */
extern void sub_0019FFF0_gen(void);
void sub_0019FFF0(void)
{
    if ((MEM32(g_esp + 4) & ~0x10u) == 0)
        shadow_constants(60, 0x001A86B8u, 12);
    sub_0019FFF0_gen();
}

#define MAX_PROGRAMS 256
static struct { uint32_t handle; gvr_vsh_program *prog; } programs[MAX_PROGRAMS];

static gvr_vsh_program *find_program(uint32_t handle)
{
    for (int i = 0; i < MAX_PROGRAMS; i++)
        if (programs[i].handle == handle && programs[i].prog)
            return programs[i].prog;
    return NULL;
}

/* D3DDevice_CreateVertexShader(pDeclaration, pFunction, pHandle, Usage) */
extern void sub_0019FD40_gen(void);
void sub_0019FD40(void)
{
    WRAP_BEGIN(4);
    uint32_t decl[96], func[1 + 4 * GVR_VSH_MAX_INSNS], nd = 0, nf = 0, handle;
    gvr_vsh_program *p;
    int slot = -1;

    sub_0019FD40_gen();
    handle = a[2] ? MEM32(a[2]) : 0;
    if (!handle || !a[1])
        return;
    for (; a[0] && nd < 96; nd++)
        if ((decl[nd] = MEM32(a[0] + 4 * nd)) == 0xFFFFFFFFu) {
            nd++;
            break;
        }
    func[0] = MEM32(a[1]);
    nf = 1 + 4 * (func[0] >> 16);
    if (nf > SDL_arraysize(func))
        nf = SDL_arraysize(func);
    for (uint32_t i = 1; i < nf; i++)
        func[i] = MEM32(a[1] + 4 * i);

    p = SDL_malloc(sizeof *p);
    if (!p)
        return;
    if (!gvr_vsh_parse(p, func, nf, a[0] ? decl : NULL, nd)) {
        SDL_Log("d3d: vertex shader 0x%08x: function header 0x%08x not handled", handle, func[0]);
        SDL_free(p);
        return;
    }
    for (int i = 0; i < MAX_PROGRAMS && slot < 0; i++)
        if (programs[i].handle == handle)
            slot = i;
    for (int i = 0; i < MAX_PROGRAMS && slot < 0; i++)
        if (!programs[i].prog)
            slot = i;
    if (slot < 0) {
        SDL_Log("d3d: more than %d vertex shaders", MAX_PROGRAMS);
        SDL_free(p);
        return;
    }
    SDL_free(programs[slot].prog);
    programs[slot].handle = handle;
    programs[slot].prog = p;
}

/* D3DDevice_SetPixelShaderConstant(Register, pConstantData, ConstantCount):
 * float4 constants 0-15, routed to a stage's C0/C1 by the definition's
 * PSC0Mapping/PSC1Mapping (a nibble per stage, 0xF = the definition's own
 * PSConstant value). */
static float psconst[16][4];
static bool psconst_set[16];

/* D3DDevice_SetPixelShader(Handle): 0 = fixed-function stages, otherwise
 * the definition at handle + 8 drives the register combiners in ff.frag.
 * Each new one is logged with its definition. */
extern void sub_001A0F10_gen(void);
void sub_001A0F10(void)
{
    WRAP_BEGIN(1);
    sub_001A0F10_gen();
    if (a[0] != st.pshader && a[0]) {
        static uint32_t seen[64];
        static int nseen;
        int i;
        for (i = 0; i < nseen && seen[i] != a[0]; i++)
            ;
        if (i == nseen && nseen < 64) {
            uint32_t def = MEM32(a[0] + 8);
            seen[nseen++] = a[0];
            SDL_Log("d3d: pixel shader 0x%08x set (%d distinct so far), definition:", a[0], nseen);
            for (int r = 0; def && r < 60; r += 10)
                SDL_Log("  ps[%2d] %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x", r,
                        MEM32(def + 4 * r), MEM32(def + 4 * r + 4), MEM32(def + 4 * r + 8),
                        MEM32(def + 4 * r + 12), MEM32(def + 4 * r + 16), MEM32(def + 4 * r + 20),
                        MEM32(def + 4 * r + 24), MEM32(def + 4 * r + 28), MEM32(def + 4 * r + 32),
                        MEM32(def + 4 * r + 36));
        }
    }
    st.pshader = a[0];
    /* The XDK's SetPixelShader loads every constant from the definition
     * into the combiners; values set earlier with SetPixelShaderConstant
     * do not survive it. Kept, a constant meant for another shader replaced
     * the graffiti shader's channel selectors and hid layers of the tag. */
    memset(psconst_set, 0, sizeof psconst_set);
}


extern void sub_001A10E0_gen(void);
void sub_001A10E0(void)
{
    WRAP_BEGIN(3);
    for (uint32_t i = 0; a[1] && i < a[2]; i++)
        if (a[0] + i < 16) {
            for (int k = 0; k < 4; k++) {
                uint32_t b = MEM32(a[1] + 16 * i + 4 * (uint32_t)k);
                memcpy(&psconst[a[0] + i][k], &b, 4);
            }
            psconst_set[a[0] + i] = true;
        }
    sub_001A10E0_gen();
}


/* D3DDevice_SetIndices(pIndexData, BaseVertexIndex) */
extern void sub_0019C410_gen(void);
void sub_0019C410(void)
{
    WRAP_BEGIN(2);
    sub_0019C410_gen();
    st.ib = a[0];
    st.base_vertex = a[1];
}

/* D3DDevice_SetVertexShader(Handle): an FVF code, or a program (bit 0 set). */
extern void sub_001A0240_gen(void);
void sub_001A0240(void)
{
    WRAP_BEGIN(1);
    sub_001A0240_gen();
    st.vshader = a[0];
}

/* D3DDevice_SetTransform(State, pMatrix) */
extern void sub_0019AFE0_gen(void);
void sub_0019AFE0(void)
{
    WRAP_BEGIN(2);
    state_init();
    if (a[0] < TS_COUNT && a[1])
        for (int i = 0; i < 16; i++) {
            uint32_t bits = MEM32(a[1] + 4 * (uint32_t)i);
            memcpy(&st.mat[a[0]][i], &bits, 4);
        }
    sub_0019AFE0_gen();
}

/* D3DDevice_SetViewport(pViewport): D3DVIEWPORT8 {X, Y, Width, Height,
 * float MinZ, float MaxZ}. */
extern void sub_0019BE20_gen(void);
void sub_0019BE20(void)
{
    WRAP_BEGIN(1);
    if (a[0]) {
        uint32_t z0 = MEM32(a[0] + 16), z1 = MEM32(a[0] + 20);
        st.vp_x = MEM32(a[0]);
        st.vp_y = MEM32(a[0] + 4);
        st.vp_w = MEM32(a[0] + 8);
        st.vp_h = MEM32(a[0] + 12);
        memcpy(&st.vp_minz, &z0, 4);
        memcpy(&st.vp_maxz, &z1, 4);
        st.have_viewport = true;
    }
    sub_0019BE20_gen();
}

/* ── Draws ────────────────────────────────────────────────────────────── */

static void mat_mul(const float *a, const float *b, float *out)
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
            float v = 0;
            for (int k = 0; k < 4; k++)
                v += a[r * 4 + k] * b[k * 4 + c];
            out[r * 4 + c] = v;
        }
}

static float f32(uint32_t va)
{
    uint32_t bits = MEM32(va);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

static void unpack_d3dcolor(uint32_t c, float out[4])
{
    out[0] = (float)((c >> 16) & 0xFF) / 255.0f;
    out[1] = (float)((c >> 8) & 0xFF) / 255.0f;
    out[2] = (float)(c & 0xFF) / 255.0f;
    out[3] = (float)(c >> 24) / 255.0f;
}

/* Pre-transformed (XYZRHW) vertices go through a pass-through program of
 * the XDK's own, one of three (SetVertexShader -> 0x001A0150): with fog
 * table mode NONE it writes oFog = specular alpha (the vertex fog factor);
 * with a table mode, oFog = 1/rhw (0x001A86E8), or z when the device's
 * flag 2 (+8) is set (0x001A87A8), as the table's distance. GunValkyrie's
 * boot logos are drawn so with linear table fog on: as specular alpha (0)
 * they came out fully fogged, black. */
static bool pre_fog_from_z(void)
{
    uint32_t dev = MEM32(D3D_DEVICE_PTR);
    return dev && (MEM32(dev + 8) & 2);
}

static void fill_draw_state(gvr_draw *d, bool pretransformed)
{
    int rtw, rth;

    memset(d, 0, sizeof *d);
    target_size(&rtw, &rth);
    {   /* who drew it (captures): the D3D call's return, then up the ebp chain */
        uint32_t bp = g_ebp;
        d->caller[0] = MEM32(g_esp);
        for (int k = 1; k < 3; k++) {
            if (bp < 0x00010000u || bp >= 0x04000000u || (bp & 3))
                break;
            d->caller[k] = MEM32(bp + 4);
            bp = MEM32(bp);
        }
    }
    d->vertex_info[0] = st.vshader;
    d->vertex_info[1] = RS(RS_LIGHTING);
    {
        uint32_t lights[8];
        d->vertex_info[2] = (RS(RS_COLORVERTEX) & 0xFF) | (uint32_t)enabled_lights(lights) << 8;
    }
    d->vertex_info[3] = (RS(RS_DIFFUSEMATERIALSOURCE) & 0xF) << 12 | (RS(RS_AMBIENTMATERIALSOURCE) & 0xF) << 8 |
                        (RS(RS_SPECULARMATERIALSOURCE) & 0xF) << 4 | (RS(RS_EMISSIVEMATERIALSOURCE) & 0xF);
    d->vertex_info[4] = RS(RS_AMBIENT);
    d->vertex_info[5] = pack_color(st.material[0]);
    d->vertex_info[6] = pack_color(st.material[1]);
    d->vertex_info[7] = pack_color(st.material[3]);
    d->ps.blend_enable = RS(RS_ALPHABLENDENABLE) != 0;
    d->ps.src_blend = (uint16_t)RS(RS_SRCBLEND);
    d->ps.dst_blend = (uint16_t)RS(RS_DESTBLEND);
    d->ps.blend_op = (uint16_t)RS(RS_BLENDOP);
    d->ps.z_enable = RS(RS_ZENABLE) != 0;
    d->ps.z_write = RS(RS_ZWRITEENABLE) != 0;
    d->ps.z_func = (uint16_t)RS(RS_ZFUNC);
    d->ps.color_write = RS(RS_COLORWRITEENABLE);
    /* D3DCULL_NONE 0, D3DCULL_CW 0x900, D3DCULL_CCW 0x901 (GL-valued). */
    d->ps.cull = RS(RS_CULLMODE) == 0x900 ? 1 : RS(RS_CULLMODE) == 0x901 ? 2 : 0;
    /* Stencil (STENCILENABLE 144 and STENCILFAIL 145: their setters write
     * there; the rest sit with the simple states). */
    if (RS(RS_STENCILENABLE)) {
        d->ps.stencil_enable = 1;
        d->ps.stencil_func = (uint16_t)RS(RS_STENCILFUNC);
        d->ps.stencil_fail = (uint16_t)RS(RS_STENCILFAIL);
        d->ps.stencil_zfail = (uint16_t)RS(RS_STENCILZFAIL);
        d->ps.stencil_pass = (uint16_t)RS(RS_STENCILPASS);
        d->ps.stencil_mask = (uint8_t)RS(RS_STENCILMASK);
        d->ps.stencil_write_mask = (uint8_t)RS(RS_STENCILWRITEMASK);
        d->stencil_ref = (uint8_t)RS(RS_STENCILREF);
    }
    /* Polygon offset, as D3DRS_ZBIAS leaves it: offset -ZBias depth units,
     * slope scale -ZBias times a constant. Our depth is 24-bit; a 16-bit
     * depth surface's unit (Orta's shadow map, LIN_D16) is 256 of ours, and
     * left unscaled the shadow pass's offset was too small to keep a lit
     * surface from shadowing itself. */
    if (RS(RS_SOLIDOFFSETENABLE)) {
        uint32_t o = RS(RS_POLYGONOFFSETZOFFSET), sl = RS(RS_POLYGONOFFSETZSLOPESCALE);
        memcpy(&d->ps.depth_bias, &o, 4);
        memcpy(&d->ps.depth_slope, &sl, 4);
        if (cur_zformat == 0x2C || cur_zformat == 0x2D || cur_zformat == 0x30 || cur_zformat == 0x31)
            d->ps.depth_bias *= 256.0f;
    }

    for (int s = 0; s < 4; s++) {
        uint32_t t = st.tex[s];
        d->ff.color_op[s][0] = (int32_t)TS(s, TSS_COLOROP);
        d->ff.color_op[s][1] = (int32_t)TS(s, TSS_COLORARG1);
        d->ff.color_op[s][2] = (int32_t)TS(s, TSS_COLORARG2);
        d->ff.color_op[s][3] = (int32_t)TS(s, TSS_COLORARG0);
        d->ff.alpha_op[s][0] = (int32_t)TS(s, TSS_ALPHAOP);
        d->ff.alpha_op[s][1] = (int32_t)TS(s, TSS_ALPHAARG1);
        d->ff.alpha_op[s][2] = (int32_t)TS(s, TSS_ALPHAARG2);
        d->ff.alpha_op[s][3] = (int32_t)TS(s, TSS_ALPHAARG0);
        d->ff.stage_misc[s][0] = (int32_t)TS(s, TSS_RESULTARG);
        d->ff.stage_misc[s][1] = t != 0;
        d->ff.stage_misc[s][2] = s;
        d->ff.tc_scale[s][0] = d->ff.tc_scale[s][1] = 1.0f;
        /* BUMPENVMAT00, 01, 11, 10, LSCALE, LOFFSET: indices 22-27, which
         * Orta's 0x002B0260 copies as they are into the NV2A's per-stage bump
         * environment methods (0x1B68). */
        for (int i = 0; i < 4; i++) {
            uint32_t m = TS(s, TSS_BUMPENVMAT00 + i);
            memcpy(&d->ff.bump_mat[s][i], &m, 4);
        }
        for (int i = 0; i < 2; i++) {
            uint32_t m = TS(s, TSS_BUMPENVMAT00 + 4 + i);
            memcpy(&d->ff.bump_lum[s][i], &m, 4);
        }
        if (t) {
            gvr_xtex_info ti;
            gvr_xtex_describe(MEM32(t + 12), MEM32(t + 16), &ti);
            if (ti.pitch && ti.width && ti.height) {    /* linear: texel coordinates */
                d->ff.tc_scale[s][0] = 1.0f / (float)ti.width;
                d->ff.tc_scale[s][1] = 1.0f / (float)ti.height;
            }
            /* A bump map in 8-bit channels with D3DTSS_COLORSIGN's blue
             * and green bits set holds (du, dv) offset by 128: Yggdrasill's
             * walls (X8R8G8B8, flat areas 0x80, slopes up to 0xF3). Read
             * as two's complement, flat was the largest negative offset, a
             * cyan haze with hard outlines over the level. Valley 1's water
             * (R5G6B5, the same COLORSIGN) is two's complement, so this is
             * for 8-bit channels only. */
            if ((ti.format == 0x06 || ti.format == 0x07 || ti.format == 0x12 || ti.format == 0x1E)
                && (TS(s, TSS_COLORSIGN) & 0xC0000000u) == 0xC0000000u)
                d->ff.tc_scale[s][3] = 2.0f;
            /* No alpha in the format: alpha reads as 1. Decoded textures
             * have it already; render targets (RGBA on our side) need it. */
            switch (ti.format) {
            case 0x03: case 0x05: case 0x07: case 0x11: case 0x1C: case 0x1E:
                d->ff.tc_scale[s][2] = 1.0f;
                break;
            case 0x28:      /* V8U8 */
                d->ff.tc_scale[s][3] = 1.0f;
                break;
            case 0x2A: case 0x2B: case 0x2E: case 0x2F:     /* D24S8, F24S8 */
            case 0x2C: case 0x2D: case 0x30: case 0x31:     /* D16, F16 */
                /* A shadow map: the texel is the comparison of r/q with the
                 * stored depth, by SHADOWFUNC (a D3DCMP_*: NEVER 0x200 up to
                 * ALWAYS 0x207), r/q in the format's depth units. */
                d->ff.stage_misc[s][3] = 8 | (int32_t)((RS(RS_SHADOWFUNC) - 0x200) & 7)
                    | (ti.format == 0x2C || ti.format == 0x2D || ti.format >= 0x30 ? 0 : 16)
                    | (gvr_gfx_depth_reversed() ? 32 : 0);      /* stored as 1 - z (renderer.c) */
                {
                    static uint32_t logged_func;
                    if (RS(RS_SHADOWFUNC) != logged_func) {
                        logged_func = RS(RS_SHADOWFUNC);
                        SDL_Log("d3d: shadow map at 0x%08x (format 0x%02x) compared with SHADOWFUNC 0x%x",
                                MEM32(t + 4), ti.format, logged_func);
                    }
                }
                break;
            }
            d->tex[s].data = MEM32(t + 4);
            d->tex[s].format_word = MEM32(t + 12);
            d->tex[s].size_word = MEM32(t + 16);
            d->tex[s].address_u = (uint8_t)TS(s, TSS_ADDRESSU);
            d->tex[s].address_v = (uint8_t)TS(s, TSS_ADDRESSV);
            d->tex[s].mag_filter = (uint8_t)TS(s, TSS_MAGFILTER);
            d->tex[s].min_filter = (uint8_t)TS(s, TSS_MINFILTER);
            /* 2D filter: Smooth. The game draws its HUD, menus and text
             * with point filtering, sharp at 640x480 and blocky when the
             * picture is scaled up: those screen-space draws filtered
             * linearly instead (a preference, off by default). */
            if (pretransformed && gvr_settings_get()->smooth_2d) {
                if (d->tex[s].mag_filter == 1)
                    d->tex[s].mag_filter = 2;
                if (d->tex[s].min_filter == 1)
                    d->tex[s].min_filter = 2;
            }
            d->tex[s].mip_filter = (uint8_t)TS(s, TSS_MIPFILTER);
        }
    }
    {
        uint32_t tf = RS(RS_TEXTUREFACTOR);
        d->ff.tfactor[0] = (float)((tf >> 16) & 0xFF) / 255.0f;
        d->ff.tfactor[1] = (float)((tf >> 8) & 0xFF) / 255.0f;
        d->ff.tfactor[2] = (float)(tf & 0xFF) / 255.0f;
        d->ff.tfactor[3] = (float)(tf >> 24) / 255.0f;
    }
    if (st.pshader) {
        /* D3DPIXELSHADERDEF, at handle + 8 (4134 and 4928 alike), in words:
         * 0 PSAlphaInputs[8], 8 FinalCombinerInputsABCD, 9 ...EFG,
         * 10 PSConstant0[8], 18 PSConstant1[8], 26 PSAlphaOutputs[8],
         * 34 PSRGBInputs[8], 42 CompareMode, 43/44 FinalCombinerConstant0/1,
         * 45 PSRGBOutputs[8], 53 PSCombinerCount, 54 PSTextureModes,
         * 57/58 PSC0Mapping/PSC1Mapping, 59 PSFinalCombinerConstants. */
        uint32_t def = MEM32(st.pshader + 8);
        if (def) {
            for (int i = 0; i < 8; i++) {
                d->ff.ps_a_in[i] = (int32_t)MEM32(def + 4 * (0 + i));
                d->ff.ps_a_out[i] = (int32_t)MEM32(def + 4 * (26 + i));
                d->ff.ps_rgb_in[i] = (int32_t)MEM32(def + 4 * (34 + i));
                d->ff.ps_rgb_out[i] = (int32_t)MEM32(def + 4 * (45 + i));
                unpack_d3dcolor(MEM32(def + 4 * (10 + i)), d->ff.ps_c0[i]);
                unpack_d3dcolor(MEM32(def + 4 * (18 + i)), d->ff.ps_c1[i]);
            }
            {   /* Constants routed from SetPixelShaderConstant. */
                uint32_t m0 = MEM32(def + 4 * 57), m1 = MEM32(def + 4 * 58);
                for (int i = 0; i < 8; i++) {
                    uint32_t k0 = (m0 >> (4 * i)) & 0xF, k1 = (m1 >> (4 * i)) & 0xF;
                    if (k0 < 0xF && psconst_set[k0])
                        memcpy(d->ff.ps_c0[i], psconst[k0], sizeof psconst[k0]);
                    if (k1 < 0xF && psconst_set[k1])
                        memcpy(d->ff.ps_c1[i], psconst[k1], sizeof psconst[k1]);
                }
            }
            d->ff.ps_final[0] = (int32_t)MEM32(def + 4 * 8);
            d->ff.ps_final[1] = (int32_t)MEM32(def + 4 * 9);
            d->ff.ps_final[2] = (int32_t)MEM32(def + 4 * 53);
            d->ff.ps_final[3] = (int32_t)MEM32(def + 4 * 54);
            unpack_d3dcolor(MEM32(def + 4 * 43), d->ff.ps_fc0);
            unpack_d3dcolor(MEM32(def + 4 * 44), d->ff.ps_fc1);
            {   /* 59 PSFinalCombinerConstants: which SetPixelShaderConstant
                 * register feeds the final combiner's C0 (bits 0-3) and C1
                 * (bits 4-7); 0xF for none. */
                uint32_t fm = MEM32(def + 4 * 59), k0 = fm & 0xF, k1 = (fm >> 4) & 0xF;
                if (k0 < 0xF && psconst_set[k0])
                    memcpy(d->ff.ps_fc0, psconst[k0], sizeof psconst[k0]);
                if (k1 < 0xF && psconst_set[k1])
                    memcpy(d->ff.ps_fc1, psconst[k1], sizeof psconst[k1]);
            }
        }
    }
    /* Fog (FOGCOLOR is state 119 in 4134: its setter writes there). */
    if (RS(RS_FOGENABLE)) {
        uint32_t v;
        d->ff.fog_mode[0] = 1;
        d->ff.fog_mode[1] = (int32_t)RS(RS_FOGTABLEMODE);
        unpack_d3dcolor(RS(RS_FOGCOLOR), d->ff.fog_color);
        v = RS(RS_FOGSTART);   memcpy(&d->ff.fog_params[0], &v, 4);
        v = RS(RS_FOGEND);     memcpy(&d->ff.fog_params[1], &v, 4);
        v = RS(RS_FOGDENSITY); memcpy(&d->ff.fog_params[2], &v, 4);
    }
    d->ff.alpha_test[0] = RS(RS_ALPHATESTENABLE) != 0;
    d->ff.alpha_test[1] = (int32_t)RS(RS_ALPHAFUNC);
    d->ff.alpha_test[2] = (int32_t)(RS(RS_ALPHAREF) & 0xFF);
    d->ff.alpha_test[3] = RS(RS_SPECULARENABLE) != 0;

    if (pretransformed || !st.have_viewport) {
        d->viewport[2] = (float)rtw;
        d->viewport[3] = (float)rth;
        d->viewport[5] = 1.0f;
    } else {
        d->viewport[0] = (float)st.vp_x;
        d->viewport[1] = (float)st.vp_y;
        d->viewport[2] = (float)st.vp_w;
        d->viewport[3] = (float)st.vp_h;
        d->viewport[4] = st.vp_minz;
        d->viewport[5] = st.vp_maxz;
    }
}

/* D3DTSS_TEXTURETRANSFORMFLAGS: stage s's coordinates times its texture
 * matrix (D3DTS_TEXTURE0 + s), as a row vector. Low byte: how many output
 * components the rasterizer uses (0 disables); 256 (PROJECTED): divide by
 * the last of them. The input is padded the way D3D pads it: the first
 * missing component is 1, so a 2D coordinate (u, v, 1, 0) picks up the
 * matrix's third row as a translation -- how textures are scrolled. */
static void texture_transform(int s, uint32_t n, float *tc)
{
    uint32_t flags = TS(s, TSS_TEXTURETRANSFORMFLAGS), count = flags & 0xFF;
    const float *m = st.mat[TS_TEXTURE0 + s];
    float in[4] = { 0, 0, 0, 0 }, out[4];

    if (!count)
        return;
    for (uint32_t c = 0; c < n && c < 4; c++)
        in[c] = tc[c];
    if (n < 4)
        in[n] = 1.0f;
    for (int c = 0; c < 4; c++)
        out[c] = in[0] * m[c] + in[1] * m[4 + c] + in[2] * m[8 + c] + in[3] * m[12 + c];
    if ((flags & 256) && count >= 2 && count <= 4 && out[count - 1] != 0.0f)
        for (uint32_t c = 0; c + 1 < count; c++)
            out[c] /= out[count - 1];
    for (int c = 0; c < 4; c++)
        tc[c] = out[c];
    /* q for the rasterizer's divide: only a fourth output component that
     * was not divided here. */
    if (count != 4 || (flags & 256))
        tc[3] = 0.0f;
}

/* D3D point size in pixels: the vertex's own (FVF PSIZE) or POINTSIZE; with
 * POINTSCALEENABLE, scaled by distance d from the eye as
 * Vh * size * sqrt(1 / (A + B d + C d^2)); then clamped to MIN..MAX. */
static float point_size(float size, float d, bool scale)
{
    float mn = lf(RS(RS_POINTSIZE_MIN)), mx = lf(RS(RS_POINTSIZE_MAX));

    if (scale) {
        float a = lf(RS(RS_POINTSCALE_A)), b = lf(RS(RS_POINTSCALE_A + 1)), c = lf(RS(RS_POINTSCALE_A + 2));
        float q = a + b * d + c * d * d;
        size = q > 0.0f ? (float)st.vp_h * size * sqrtf(1.0f / q) : 0.0f;
    }
    if (size < mn) size = mn;
    if (mx > 0.0f && size > mx) size = mx;
    return size;
}

/* Where an FVF puts each element in a vertex. */
typedef struct fvf_layout {
    bool     pre, has_diffuse, has_specular, has_normal;
    uint32_t normal_off, psize_off, diffuse_off, specular_off, size;
    uint32_t ntc, tc_off[4], tc_n[4];
} fvf_layout;

static bool layout_fvf(uint32_t fvf, fvf_layout *l)
{
    uint32_t pos = fvf & 0x00E, off;

    memset(l, 0, sizeof *l);
    l->pre = pos == 0x004;
    l->has_diffuse = (fvf & 0x40) != 0;
    l->has_specular = (fvf & 0x80) != 0;
    l->has_normal = (fvf & 0x10) != 0;
    l->ntc = (fvf >> 8) & 0xF;
    if (pos == 0x002) off = 12;
    else if (pos == 0x004) off = 16;
    else if (pos >= 0x006 && pos <= 0x00C) off = 12 + 4 * ((pos - 0x004) / 2);
    else return false;
    if (fvf & 0x010) { l->normal_off = off; off += 12; }   /* normal */
    if (fvf & 0x020) { l->psize_off = off; off += 4; }     /* point size */
    if (l->has_diffuse) { l->diffuse_off = off; off += 4; }
    if (l->has_specular) { l->specular_off = off; off += 4; }
    for (uint32_t i = 0; i < l->ntc && i < 4; i++) {
        static const uint32_t sizes[4] = { 2, 3, 4, 1 };
        l->tc_n[i] = sizes[(fvf >> (16 + 2 * i)) & 3];
        l->tc_off[i] = off;
        off += 4 * l->tc_n[i];
    }
    l->size = off;
    return true;
}

/* D3DTSS_TEXCOORDINDEX: the coordinate set in the low word; the high word
 * asks for generated coordinates instead (D3DTSS_TCI_*): 1 camera-space
 * normal, 2 camera-space position; others are not handled (0). */
static void stage_coords(bool pre, uint32_t set_of[4], uint32_t gen[4])
{
    for (int s = 0; s < 4; s++) {
        set_of[s] = TS(s, TSS_TEXCOORDINDEX) & 0xFFFF;
        gen[s] = pre ? 0 : TS(s, TSS_TEXCOORDINDEX) >> 16;
        if (gen[s] > 2) {
            static uint32_t warned;
            if (!(warned & (1u << (gen[s] & 31)))) {
                warned |= 1u << (gen[s] & 31);
                SDL_Log("d3d: texture coordinate generation 0x%x not handled", gen[s] << 16);
            }
            gen[s] = 0;
        }
    }
}

/* The normal the hardware holds. Each vertex attribute's register keeps
 * the value of the last vertex a draw streamed (the last index, for an
 * indexed draw; xemu does the same), and a draw whose format has no normal
 * is lit with that one (a JSRF map panel, lit FVF 0x102
 * drawn after FVF 0x112 pins, was black with a zero normal). Set by
 * latch_normal after every draw and by SetVertexData*(D3DVSDE_NORMAL). */
static float latched_normal[3];

/* Fetch vertices [first, first + count) of an FVF stream into our layout. */
static bool fetch_fvf(uint32_t fvf, uint32_t base, uint32_t stride, uint32_t first, uint32_t count,
                      gvr_vertex *out, bool *pretransformed)
{
    fvf_layout l;
    uint32_t ntc, *tc_off = l.tc_off, *tc_n = l.tc_n;
    uint32_t diffuse_off, specular_off, normal_off, psize_off, set_of[4], gen[4];
    bool has_diffuse, has_specular, has_normal;
    bool lit, scale;
    uint32_t lights[8];
    int nlights = 0;
    float wvp[16], wv[16];
    int rtw, rth;

    if (!layout_fvf(fvf, &l))
        return false;
    *pretransformed = l.pre;
    ntc = l.ntc;
    diffuse_off = l.diffuse_off; specular_off = l.specular_off;
    normal_off = l.normal_off; psize_off = l.psize_off;
    has_diffuse = l.has_diffuse; has_specular = l.has_specular; has_normal = l.has_normal;
    if (!stride)
        stride = l.size;
    stage_coords(l.pre, set_of, gen);

    target_size(&rtw, &rth);
    lit = !*pretransformed && RS(RS_LIGHTING);
    if (lit)
        nlights = enabled_lights(lights);
    scale = !*pretransformed && RS(RS_POINTSCALEENABLE);
    mat_mul(st.mat[TS_WORLD], st.mat[TS_VIEW], wv);
    mat_mul(wv, st.mat[TS_PROJECTION], wvp);

    for (uint32_t i = 0; i < count; i++) {
        uint32_t v = base + (first + i) * stride;
        gvr_vertex *o = &out[i];
        float x = f32(v), y = f32(v + 4), z = f32(v + 8);

        memset(o, 0, sizeof *o);
        if (*pretransformed) {
            float rhw = f32(v + 12), w = rhw != 0.0f ? 1.0f / rhw : 1.0f;
            o->pos[0] = (x / (float)rtw * 2.0f - 1.0f) * w;
            o->pos[1] = (1.0f - y / (float)rth * 2.0f) * w;
            o->pos[2] = z * w;
            o->pos[3] = w;
        } else {
            for (int c = 0; c < 4; c++)
                o->pos[c] = x * wvp[c] + y * wvp[4 + c] + z * wvp[8 + c] + wvp[12 + c];
        }
        o->diffuse = has_diffuse ? MEM32(v + diffuse_off) : 0xFFFFFFFFu;
        o->specular = has_specular ? MEM32(v + specular_off) : 0;
        {
            float e[3] = { 0, 0, 0 };
            if (scale)
                for (int c = 0; c < 3; c++)
                    e[c] = x * wv[c] + y * wv[4 + c] + z * wv[8 + c] + wv[12 + c];
            o->psize = point_size(fvf & 0x020 ? f32(v + psize_off) : lf(RS(RS_POINTSIZE)),
                                  sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]), scale);
        }
        if (lit) {
            const float *w = st.mat[TS_WORLD];
            float wp[3], wn[3] = { 0, 0, 0 };
            for (int c = 0; c < 3; c++)
                wp[c] = x * w[c] + y * w[4 + c] + z * w[8 + c] + w[12 + c];
            {   /* without a normal in the stream: the latched one */
                float nx = latched_normal[0], ny = latched_normal[1], nz = latched_normal[2], len;
                if (has_normal)
                    nx = f32(v + normal_off), ny = f32(v + normal_off + 4), nz = f32(v + normal_off + 8);
                for (int c = 0; c < 3; c++)
                    wn[c] = nx * w[c] + ny * w[4 + c] + nz * w[8 + c];
                len = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
                if (len > 0)
                    for (int c = 0; c < 3; c++)
                        wn[c] /= len;
            }
            {
                uint32_t sc;
                o->diffuse = light_vertex(wp, wn, o->diffuse, o->specular, has_diffuse, has_specular, lights,
                                          nlights, &sc);
                o->specular = sc;       /* alpha 0: no fog from it, as before */
            }
        }
        /* Fog coordinate: eye depth for table fog, else the specular
         * alpha as the factor (no specular: no fog). Pre-transformed
         * vertices with table fog: what the XDK's pass-through program
         * gives (pre_fog_from_z). */
        if (!*pretransformed && RS(RS_FOGTABLEMODE))
            o->fog = x * wv[2] + y * wv[6] + z * wv[10] + wv[14];
        else if (*pretransformed && RS(RS_FOGTABLEMODE))
            o->fog = pre_fog_from_z() ? z : o->pos[3];
        else
            o->fog = has_specular ? (float)(o->specular >> 24) / 255.0f : 1.0f;
        for (int s = 0; s < 4; s++) {
            uint32_t set = set_of[s];
            if (gen[s]) {
                /* TCI_CAMERASPACENORMAL (1): the unit normal in camera
                 * space; TCI_CAMERASPACEPOSITION (2): the position. Three
                 * components, then the stage's texture transform. */
                float g[3] = { 0, 0, 0 }, len;
                if (gen[s] == 2) {
                    for (int c = 0; c < 3; c++)
                        g[c] = x * wv[c] + y * wv[4 + c] + z * wv[8 + c] + wv[12 + c];
                } else if (has_normal) {
                    float nx = f32(v + normal_off), ny = f32(v + normal_off + 4), nz = f32(v + normal_off + 8);
                    for (int c = 0; c < 3; c++)
                        g[c] = nx * wv[c] + ny * wv[4 + c] + nz * wv[8 + c];
                    len = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
                    if (len > 0)
                        for (int c = 0; c < 3; c++)
                            g[c] /= len;
                }
                memcpy(o->tc[s], g, sizeof g);
                texture_transform(s, 3, o->tc[s]);
                continue;
            }
            if (set < ntc && set < 4)
                for (uint32_t c = 0; c < tc_n[set]; c++)
                    o->tc[s][c] = f32(v + tc_off[set] + 4 * c);
            if (!*pretransformed && set < ntc && set < 4)
                texture_transform(s, tc_n[set], o->tc[s]);
        }
    }
    return true;
}

/* The same draw for shaders/fvf.vert: the layout, transforms, texture
 * stages, material and lights as uniforms, and the game's vertex bytes
 * from the draw's first vertex on. False for an FVF fetch_fvf rejects. */
static bool fvf_gpu_job(uint32_t fvf, uint32_t base, uint32_t stride, uint32_t first, uint32_t count,
                        gvr_gpu_fvf *g)
{
    static const int src_rs[4] = { RS_DIFFUSEMATERIALSOURCE, RS_AMBIENTMATERIALSOURCE,
                                   RS_SPECULARMATERIALSOURCE, RS_EMISSIVEMATERIALSOURCE };
    gvr_fvf_uniforms *u = &g->u;
    fvf_layout l;
    uint32_t set_of[4], gen[4], lights[8];
    int rtw, rth, flags = 0, nlights = 0;

    if (!layout_fvf(fvf, &l))
        return false;
    if (!stride)
        stride = l.size;
    /* Lights and material only for a lit draw (filled below); the shader
     * reads them only then, and they are most of the block. */
    memset(g, 0, offsetof(gvr_gpu_fvf, u) + offsetof(gvr_fvf_uniforms, material));
    g->data = (const uint8_t *)XBOX_PTR(base + first * stride);
    g->bytes = count * stride + 64;     /* as for vertex programs */

    if (l.pre) flags |= GVR_FVF_PRE;
    if (l.has_diffuse) flags |= GVR_FVF_DIFFUSE;
    if (l.has_specular) flags |= GVR_FVF_SPECULAR;
    if (l.has_normal) flags |= GVR_FVF_NORMAL;
    if (!l.pre && RS(RS_LIGHTING)) flags |= GVR_FVF_LIT;
    if (RS(RS_FOGTABLEMODE)) flags |= GVR_FVF_FOGTABLE;
    if (l.pre && RS(RS_FOGTABLEMODE) && pre_fog_from_z()) flags |= GVR_FVF_PRE_FOG_Z;
    u->layout0[1] = (int32_t)stride;
    u->layout0[2] = flags;
    u->layout0[3] = (int32_t)l.ntc;
    u->offs[0] = (int32_t)l.normal_off;
    u->offs[1] = (int32_t)l.diffuse_off;
    u->offs[2] = (int32_t)l.specular_off;
    stage_coords(l.pre, set_of, gen);
    for (int s = 0; s < 4; s++) {
        u->tc_off[s] = (int32_t)l.tc_off[s];
        u->tc_n[s] = (int32_t)l.tc_n[s];
        u->stage_set[s] = (int32_t)set_of[s];
        u->stage_gen[s] = (int32_t)gen[s];
        u->stage_tt[s] = (int32_t)TS(s, TSS_TEXTURETRANSFORMFLAGS);
        memcpy(u->tex[s], st.mat[TS_TEXTURE0 + s], sizeof u->tex[s]);
    }
    target_size(&rtw, &rth);
    u->rt[0] = (float)rtw;
    u->rt[1] = (float)rth;
    mat_mul(st.mat[TS_WORLD], st.mat[TS_VIEW], u->wv);
    mat_mul(u->wv, st.mat[TS_PROJECTION], u->wvp);
    /* Reversed depth (renderer.c): w - z as its own column, in double from
     * the projection's columns, so the shader's 1 - z does not come from
     * subtracting two nearly equal floats. */
    for (int i = 0; i < 4; i++) {
        double acc = 0.0;
        for (int k = 0; k < 4; k++)
            acc += (double)u->wv[i * 4 + k] *
                   ((double)st.mat[TS_PROJECTION][k * 4 + 3] - (double)st.mat[TS_PROJECTION][k * 4 + 2]);
        u->rz[i] = (float)acc;
    }
    memcpy(u->world, st.mat[TS_WORLD], sizeof u->world);
    if (!(flags & GVR_FVF_LIT))
        return true;

    memset(u->material, 0, sizeof *u - offsetof(gvr_fvf_uniforms, material));
    memcpy(u->material, st.material, sizeof u->material);
    memcpy(u->normal, latched_normal, sizeof latched_normal);
    for (int k = 0; k < 4; k++)
        u->mat_src[k] = (int32_t)RS(src_rs[k]);
    unpack_d3dcolor(RS(RS_AMBIENT), u->ambient);
    u->spec[0] = st.power;
    u->spec[1] = RS(RS_LOCALVIEWER) != 0;
    u->spec[2] = RS(RS_SPECULARENABLE) != 0;
    if (RS(RS_SPECULARENABLE))
        viewer_of(u->eye, u->to_viewer);
    nlights = enabled_lights(lights);
    u->light_info[0] = nlights;
    u->light_info[1] = RS(RS_COLORVERTEX) != 0;
    for (int i = 0; i < nlights; i++) {
        float (*o)[4] = u->light[i];
        uint32_t L[26];
        float dl;

        /* D3DLIGHT8 in words, as light_vertex reads them */
        for (int k = 0; k < 26; k++)
            L[k] = MEM32(lights[i] + 4 * k);
        dl = sqrtf(lf(L[16]) * lf(L[16]) + lf(L[17]) * lf(L[17]) + lf(L[18]) * lf(L[18]));
        o[0][0] = (float)L[0];
        o[0][1] = lf(L[19]);
        o[0][2] = lf(L[20]);
        for (int c = 0; c < 3; c++) {
            o[1][c] = lf(L[1 + c]);
            o[2][c] = lf(L[9 + c]);
            o[3][c] = lf(L[13 + c]);
            o[4][c] = lf(L[16 + c]);
            o[7][c] = lf(L[5 + c]);
        }
        if (L[0] == 3)                  /* directional: unit, towards the light */
            for (int c = 0; c < 3; c++)
                o[4][c] = dl > 0 ? -lf(L[16 + c]) / dl : -lf(L[16 + c]);
        o[5][0] = lf(L[21]);
        o[5][1] = lf(L[22]);
        o[5][2] = lf(L[23]);
        o[5][3] = dl;
        o[6][0] = cosf(lf(L[24]) * 0.5f);
        o[6][1] = cosf(lf(L[25]) * 0.5f);
    }
    return true;
}

static uint32_t pack_color(const float *c)
{
    uint32_t r[4];
    for (int i = 0; i < 4; i++) {
        float v = c[i] != c[i] ? 0.0f : c[i] < 0.0f ? 0.0f : c[i] > 1.0f ? 1.0f : c[i];
        r[i] = (uint32_t)(v * 255.0f + 0.5f);
    }
    return (r[3] << 24) | (r[0] << 16) | (r[1] << 8) | r[2];
}

/* Run the current vertex program over vertices [first, first + count).
 * base/stride describe stream 0 (a user-pointer draw passes its own); the
 * other streams come from SetStreamSource.
 *
 * The XDK ends every program with its viewport transform: oPos.xyz =
 * clip.xyz / w * c[58] + c[59] (D3D's c[-38]/c[-37]), which the hardware
 * mirrors from the viewport. We supply those two constants and undo the
 * transform to get the clip-space position the renderer takes. */
typedef struct vsh_job {
    const gvr_vsh_program *p;
    uint32_t handle;
    uint32_t sbase[16], sstride[16], first;
    float scale[3], offset[3], zs;
    gvr_vertex *out;
} vsh_job;

/* One vertex's inputs, as its declaration describes them. */
static void vsh_inputs(const vsh_job *j, uint32_t i, float in[GVR_VSH_INPUTS][4])
{
    const gvr_vsh_program *p = j->p;

    for (int r = 0; r < GVR_VSH_INPUTS; r++) {
        const gvr_vsh_input *in_r = &p->input[r];
        if (!(p->inputs_read & (1u << r)))
            continue;
        if (in_r->present && j->sbase[in_r->stream]) {
            uint32_t va = j->sbase[in_r->stream] + (j->first + i) * j->sstride[in_r->stream] + in_r->offset;
            gvr_vsh_fetch(in_r->type, (const uint8_t *)XBOX_PTR(va), in[r]);
        } else {
            in[r][0] = in[r][1] = in[r][2] = 0.0f;
            in[r][3] = 1.0f;
        }
    }
}

/* One vertex's outputs into the renderer's vertex. */
static void vsh_unpack(const vsh_job *j, uint32_t i, float in[GVR_VSH_INPUTS][4], float o[VSH_OUTPUTS][4])
{
    const gvr_vsh_program *p = j->p;
    gvr_vertex *v = &j->out[i];
    float cw = o[VSH_OPOS][3];

    {   /* GVR_VSH_BAD=n: for the first n vertices that land far outside
         * the screen, log the inputs and re-run with an instruction trace. */
        static int budget = -1;
        static SDL_AtomicInt left;
        float x = (o[VSH_OPOS][0] - j->offset[0]) / j->scale[0];
        if (budget < 0) {
            budget = getenv("GVR_VSH_BAD") ? atoi(getenv("GVR_VSH_BAD")) : 0;
            SDL_SetAtomicInt(&left, budget);
        }
        if (budget > 0 && (fabsf(x) > 50.0f || !(cw == cw)) && SDL_AddAtomicInt(&left, -1) > 0) {
            static SDL_Mutex *mx;
            float o2[VSH_OUTPUTS][4];
            if (!mx) mx = SDL_CreateMutex();
            SDL_LockMutex(mx);
            SDL_Log("vsh bad: program 0x%08x vertex %u (%u insns) oPos %g %g %g %g frame %llu", j->handle,
                    j->first + i, p->count, o[VSH_OPOS][0], o[VSH_OPOS][1], o[VSH_OPOS][2], o[VSH_OPOS][3],
                    (unsigned long long)gvr_gfx_frame_count());
            for (int r = 0; r < GVR_VSH_INPUTS; r++)
                if (p->inputs_read & (1u << r))
                    SDL_Log("vsh bad:   v%d type 0x%02x stream %u +%u = %g %g %g %g", r, p->input[r].type,
                            p->input[r].stream, p->input[r].offset, in[r][0], in[r][1], in[r][2], in[r][3]);
            gvr_vsh_trace = true;
            gvr_vsh_run(p, (const float (*)[4])in, vconst, o2);
            gvr_vsh_trace = false;
            SDL_UnlockMutex(mx);
        }
    }
    v->pos[0] = (o[VSH_OPOS][0] - j->offset[0]) / j->scale[0] * cw;
    v->pos[1] = (o[VSH_OPOS][1] - j->offset[1]) / j->scale[1] * cw;
    v->pos[2] = (o[VSH_OPOS][2] - j->offset[2]) / j->zs * cw;
    v->pos[3] = cw;
    v->diffuse = pack_color(o[VSH_OD0]);
    v->specular = pack_color(o[VSH_OD1]);
    v->fog = o[VSH_OFOG][0];
    v->psize = point_size(o[VSH_OPTS][0], 0.0f, false);
    for (int t = 0; t < 4; t++)
        memcpy(v->tc[t], o[VSH_OT0 + t], sizeof v->tc[t]);
}

/* Vertices [lo, hi) of a job: fetch the inputs, run the program, unpack.
 * Four at a time (gvr_vsh_run4), the last group padded with its last
 * vertex; a program that writes constants one by one, in order. */
static void vsh_range(void *ctx, uint32_t lo, uint32_t hi)
{
    const vsh_job *j = ctx;
    const gvr_vsh_program *p = j->p;
    float in[4][GVR_VSH_INPUTS][4], o[4][VSH_OUTPUTS][4];

    for (int l = 0; l < 4; l++)
        for (int r = 0; r < GVR_VSH_INPUTS; r++) {
            in[l][r][0] = in[l][r][1] = in[l][r][2] = 0.0f;
            in[l][r][3] = 1.0f;
        }
    if (p->writes_constants) {
        for (uint32_t i = lo; i < hi; i++) {
            vsh_inputs(j, i, in[0]);
            gvr_vsh_run(p, (const float (*)[4])in[0], vconst, o[0]);
            vsh_unpack(j, i, in[0], o[0]);
        }
        return;
    }
    for (uint32_t i = lo; i < hi; i += 4) {
        uint32_t n = hi - i < 4 ? hi - i : 4;
        for (uint32_t l = 0; l < 4; l++)
            vsh_inputs(j, i + (l < n ? l : n - 1), in[l]);
        gvr_vsh_run4(p, (const float (*)[GVR_VSH_INPUTS][4])in, vconst, o);
        for (uint32_t l = 0; l < n; l++)
            vsh_unpack(j, i + l, in[l], o[l]);
    }
}

/* Run the current vertex program over vertices [first, first + count).
 * base/stride describe stream 0 (a user-pointer draw passes its own); the
 * other streams come from SetStreamSource. Vertices are independent, so a
 * large draw is spread over worker threads, unless the program writes the
 * constant file (that persists from vertex to vertex, so order matters).
 *
 * The XDK ends every program with its viewport transform: oPos.xyz =
 * clip.xyz / w * c[58] + c[59] (D3D's c[-38]/c[-37]), which the hardware
 * mirrors from the viewport. We supply those two constants and undo the
 * transform to get the clip-space position the renderer takes. */
/* The constant file a program runs with: the game's (the library's shadow
 * of it), and in c[58] and c[59] the viewport transform the XDK ends every
 * program with, as the hardware mirrors it from the viewport. Returns that
 * transform's scale and offset, and the depth scale to undo it with. */
static void vsh_constants(float scale[3], float offset[3], float *zs_out)
{
    float x = 0, y = 0, w = 640, h = 480, zs = 16777215.0f, zo = 0;
    int rtw, rth;

    memcpy(vconst, VSH_SHADOW_PTR, sizeof vconst);
    target_size(&rtw, &rth);
    if (st.have_viewport) {
        x = (float)st.vp_x; y = (float)st.vp_y; w = (float)st.vp_w; h = (float)st.vp_h;
        zs = 16777215.0f * (st.vp_maxz - st.vp_minz);
        zo = 16777215.0f * st.vp_minz;
    } else {
        w = (float)rtw; h = (float)rth;
    }
    scale[0] = w * 0.5f; scale[1] = -h * 0.5f; scale[2] = zs;
    offset[0] = x + w * 0.5f + 0.53125f; offset[1] = y + h * 0.5f + 0.53125f; offset[2] = zo;
    for (int k = 0; k < 3; k++) {
        vconst[58][k] = scale[k];
        vconst[59][k] = offset[k];
    }
    *zs_out = zs != 0.0f ? zs : 1.0f;
}

/* The same draw for shaders/vsh.vert: the constants, the viewport
 * transform, and the streams the program reads as the game's bytes from
 * the draw's first vertex on. */
static void vsh_gpu_job(const gvr_vsh_program *p, uint32_t base, uint32_t stride, uint32_t first,
                        uint32_t count, gvr_gpu_vsh *g)
{
    uint32_t sbase[16], sstride[16];
    float zs;

    memset(g, 0, sizeof *g);
    vsh_constants(g->vp_scale, g->vp_offset, &zs);
    g->vp_offset[3] = zs;
    g->constants = (const float (*)[4])vconst;
    g->consts_read = p->consts_read;
    g->program = p->gpu_program;
    g->count = p->count;
    for (int s = 0; s < 16; s++) {
        sbase[s] = st.vbs[s] ? MEM32(st.vbs[s] + 4) | 0x80000000u : 0;
        sstride[s] = st.strides[s];
    }
    sbase[0] = base;
    sstride[0] = stride;
    for (int r = 0; r < GVR_VSH_INPUTS; r++) {
        const gvr_vsh_input *in = &p->input[r];
        uint32_t s = in->stream & 15;
        g->input[r][0] = -1;
        if (!(p->inputs_read & (1u << r)) || !in->present || !sbase[s])
            continue;
        if (!g->stream_bytes[s]) {
            g->stream_data[s] = (const uint8_t *)XBOX_PTR(sbase[s] + first * sstride[s]);
            /* the last vertex's attributes may run past its stride */
            g->stream_bytes[s] = count * sstride[s] + 64;
        }
        g->input[r][0] = (int32_t)s;
        g->input[r][1] = (int32_t)sstride[s];
        g->input[r][2] = in->offset;
        g->input[r][3] = in->type;
    }
    /* Where the draw is: its first and last vertex through the program on
     * the CPU (a GPU program writes no constants, so the file is safe).
     * Frame interpolation pairs alike draws by these: episode 4's alike
     * battleships read all 192 registers through a0, and by constants a
     * ship looked no nearer its own last frame than another ship. */
    if (count) {
        vsh_job j;
        float in[GVR_VSH_INPUTS][4], out[VSH_OUTPUTS][4];
        memset(&j, 0, sizeof j);
        j.p = p;
        j.first = first;
        memcpy(j.sbase, sbase, sizeof sbase);
        memcpy(j.sstride, sstride, sizeof sstride);
        for (int k = 0; k < 2; k++) {
            vsh_inputs(&j, k ? count - 1 : 0, in);
            gvr_vsh_run(p, (const float (*)[4])in, vconst, out);
            memcpy(g->anchor[k], out[VSH_OPOS], sizeof g->anchor[k]);
        }
        g->anchored = true;
    }
}

/* Vertex programs go to the GPU when the setting asks for it, and the
 * program can (it does not write constants) and has been handed over. */
static bool use_gpu_vsh(gvr_vsh_program *p)
{
    if (!gvr_settings_get()->gpu_vertex || gvr_gfx_vertex_shader_failed(false) || p->writes_constants)
        return false;
    if (p->gpu_program < 0) {
        static uint32_t code[8 * GVR_VSH_MAX_INSNS];
        if (!gvr_vsh_gpu_code(p, code))
            return false;
        p->gpu_program = gvr_gfx_vsh_program(code, p->count);
        if (p->gpu_program < 0) {
            p->gpu_program = -2;        /* the renderer cannot */
            return false;
        }
    }
    return p->gpu_program >= 0;
}

static bool fetch_vsh(const gvr_vsh_program *p, uint32_t base, uint32_t stride,
                      uint32_t first, uint32_t count, gvr_vertex *out)
{
    vsh_job j;
    uint64_t t0;

    vsh_constants(j.scale, j.offset, &j.zs);
    j.p = p;
    j.handle = st.vshader;
    j.first = first;
    j.out = out;
    for (int s = 0; s < 16; s++) {
        j.sbase[s] = st.vbs[s] ? MEM32(st.vbs[s] + 4) | 0x80000000u : 0;
        j.sstride[s] = st.strides[s];
    }
    j.sbase[0] = base;
    j.sstride[0] = stride;

    t0 = SDL_GetPerformanceCounter();
    if (p->writes_constants)
        vsh_range(&j, 0, count);
    else
        gvr_vsh_parallel(count, vsh_range, &j);

    /* Once a second: how many vertices the programs ran on, and the time. */
    {
        static uint64_t ticks, verts, since;
        uint64_t now = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
        ticks += now - t0;
        verts += count;
        if (!since)
            since = now;
        if (now - since >= f) {
            SDL_Log("vsh: %llu vertices/s, %.1f ms/s in vertex programs",
                    (unsigned long long)(verts * f / (now - since)),
                    1000.0 * (double)ticks / (double)(now - since));
            ticks = verts = 0;
            since = now;
        }
    }
    return true;
}

/* Turn a D3DPRIMITIVETYPE run of n vertices into list indices. Returns the
 * topology (0 triangles, 1 lines, 2 points, 3 triangle strip) and the index
 * count. Strips go to the GPU as strips: the same triangles, with the same
 * alternating winding, from a third of the indices. */
static uint32_t build_indices(uint32_t type, const uint32_t *in, uint32_t n, uint32_t *out, uint8_t *topology)
{
    uint32_t k = 0;
    *topology = 0;
    switch (type) {
    case 1: *topology = 2; for (uint32_t i = 0; i < n; i++) out[k++] = in[i]; break;
    case 2: *topology = 1; for (uint32_t i = 0; i + 1 < n; i += 2) { out[k++] = in[i]; out[k++] = in[i + 1]; } break;
    case 3: case 4:
        *topology = 1;
        for (uint32_t i = 0; i + 1 < n; i++) { out[k++] = in[i]; out[k++] = in[i + 1]; }
        if (type == 3 && n > 2) { out[k++] = in[n - 1]; out[k++] = in[0]; }
        break;
    case 5: for (uint32_t i = 0; i + 2 < n; i += 3) { out[k++] = in[i]; out[k++] = in[i + 1]; out[k++] = in[i + 2]; } break;
    case 6:
        *topology = 3;
        if (n >= 3) {
            memcpy(out, in, n * sizeof *out);
            k = n;
        }
        break;
    case 7: case 10:
        for (uint32_t i = 1; i + 1 < n; i++) { out[k++] = in[0]; out[k++] = in[i]; out[k++] = in[i + 1]; }
        break;
    case 8:
        for (uint32_t i = 0; i + 3 < n; i += 4) {
            out[k++] = in[i]; out[k++] = in[i + 1]; out[k++] = in[i + 2];
            out[k++] = in[i]; out[k++] = in[i + 2]; out[k++] = in[i + 3];
        }
        break;
    case 9:
        for (uint32_t i = 0; i + 3 < n; i += 2) {
            out[k++] = in[i];     out[k++] = in[i + 1]; out[k++] = in[i + 2];
            out[k++] = in[i + 1]; out[k++] = in[i + 3]; out[k++] = in[i + 2];
        }
        break;
    default:
        break;
    }
    return k;
}

/* Draw a point list as quads of each vertex's psize pixels, square on the
 * screen, the way the hardware rasterizes points. With POINTSPRITEENABLE the
 * texture coordinates run from (0, 0) at the top left to (1, 1). */
static void draw_points(gvr_draw *d, const gvr_vertex *v, const uint32_t *order, uint32_t n)
{
    static gvr_vertex *qv;
    static uint32_t *qi, cap;
    bool sprite = RS(RS_POINTSPRITEENABLE) != 0;
    float vw = d->viewport[2] > 0.0f ? d->viewport[2] : 1.0f, vh = d->viewport[3] > 0.0f ? d->viewport[3] : 1.0f;

    if (n > cap) {
        cap = n * 2;
        qv = SDL_realloc(qv, cap * 4 * sizeof *qv);
        qi = SDL_realloc(qi, cap * 6 * sizeof *qi);
    }
    for (uint32_t i = 0; i < n; i++) {
        const gvr_vertex *p = &v[order[i]];
        /* Half the size in clip units: 2 / viewport pixels per pixel. */
        float hx = p->psize / vw * p->pos[3], hy = p->psize / vh * p->pos[3];
        for (int c = 0; c < 4; c++) {
            gvr_vertex *o = &qv[i * 4 + c];
            float sx = (c & 1) ? 1.0f : 0.0f, sy = (c & 2) ? 1.0f : 0.0f;
            *o = *p;
            o->pos[0] += (sx * 2.0f - 1.0f) * hx;
            o->pos[1] -= (sy * 2.0f - 1.0f) * hy;
            if (sprite)
                for (int s = 0; s < 4; s++) {
                    o->tc[s][0] = sx;
                    o->tc[s][1] = sy;
                    o->tc[s][2] = 0.0f;
                    o->tc[s][3] = 1.0f;
                }
        }
        qi[i * 6 + 0] = i * 4;     qi[i * 6 + 1] = i * 4 + 1; qi[i * 6 + 2] = i * 4 + 2;
        qi[i * 6 + 3] = i * 4 + 1; qi[i * 6 + 4] = i * 4 + 3; qi[i * 6 + 5] = i * 4 + 2;
    }
    d->ps.topology = 0;
    d->ps.cull = 0;             /* points have no facing */
    hud_frame_draws++;
    gvr_gfx_draw(d, qv, n * 4, qi, n * 6);
}

static bool fvf_on_gpu_job(uint32_t base, uint32_t stride, uint32_t first, uint32_t count, gvr_gpu_fvf *g)
{
    Uint64 t = SDL_GetTicksNS();
    bool ok = fvf_gpu_job(st.vshader, base, stride, first, count, g);
    perf_ns[PERF_FVF] += SDL_GetTicksNS() - t;
    return ok;
}

static bool timed_fvf(uint32_t fvf, uint32_t base, uint32_t stride, uint32_t first, uint32_t count,
                      gvr_vertex *out, bool *pre)
{
    Uint64 t = SDL_GetTicksNS();
    bool ok = fetch_fvf(fvf, base, stride, first, count, out, pre);
    perf_ns[PERF_FVF] += SDL_GetTicksNS() - t;
    return ok;
}

/* Widescreen (src/guest/widescreen.c): whether this draw is screen-space
 * 2D -- pre-transformed (XYZRHW) fixed-function vertices on the back
 * buffer: GunValkyrie's HUD, menus, text and fades -- and if so the bounds
 * of its vertices, in the game's pixels. (Orta Recomp asked this only of
 * its one HUD routine, and only wider than 16:9, where its own 16:9 layout
 * ran out; GunValkyrie lays everything out for 4:3.) */
static bool hud_sprite(uint32_t base, uint32_t stride, uint32_t first, uint32_t count, float box[4])
{
    if (!count || !gvr_widescreen_drawn() || cur_rt.data)
        return false;
    if ((st.vshader & 1) || (st.vshader & 0x00E) != 0x004)
        return false;
    box[0] = box[1] = 1e9f;
    box[2] = box[3] = -1e9f;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t w[2] = { MEM32(base + (first + i) * stride), MEM32(base + (first + i) * stride + 4) };
        float p[2];
        memcpy(p, w, sizeof p);
        box[0] = SDL_min(box[0], p[0]);
        box[1] = SDL_min(box[1], p[1]);
        box[2] = SDL_max(box[2], p[0]);
        box[3] = SDL_max(box[3], p[1]);
    }
    return true;
}

/* 2D on a wider screen. The game lays its 2D out for 4:3 in a frame the
 * window shows wider, so each screen-space draw is squeezed back by 4:3
 * over the screen's shape. About the middle (Display > HUD Centered: the
 * 4:3 layout in the middle of the screen), or with Edges out to the side
 * its middle is on (below). A sprite as wide as the screen is a backdrop
 * or a picture (below). The factor in *k (1: none) and the point it is
 * about, in normalised x (-1 left, 0 middle, 1 right), in *anchor. */
#define HUD_SPLIT_MAX 256             /* vertices: a batch up to 64 quads is split */
static float hud_vertex_anchor[HUD_SPLIT_MAX];
static bool hud_split;                  /* the draw's anchor is per vertex, in hud_vertex_anchor */
static bool hud_doors;                  /* a picture that covers what is under it: the strips beside it too */

/* The side a HUD piece from x0 to x1 goes to: by its middle; a piece
 * wider than half the screen (the dialogue panel the left gauge turns into,
 * x -112..599 of 640, and the same panel as it swings in) by the edge it
 * hugs, as its middle crosses the centre as it animates. A wide one well in
 * from both edges (the map, a title card) stays. */
static float hud_side(float x0, float x1, int rtw)
{
    float mid = (x0 + x1) * 0.5f, w = (float)rtw;

    if (x1 - x0 > w * 0.5f) {
        float left = x0, right = w - x1;
        if (SDL_min(left, right) >= w * 0.15f)
            return 0.0f;
        return left <= right ? -1.0f : 1.0f;
    }
    return mid < w * 0.45f ? -1.0f : mid > w * 0.55f ? 1.0f : 0.0f;
}

static bool hud_in_panel(const float b[4], float *side)
{
    for (int i = hud_panel_count - 1; i >= 0; i--) {
        const float *p = hud_panels[i].box;
        if (b[0] >= p[0] - 1.0f && b[2] <= p[2] + 1.0f && b[1] >= p[1] - 1.0f && b[3] <= p[3] + 1.0f) {
            *side = hud_panels[i].side;
            return true;
        }
    }
    return false;
}

/* HUD Edges for one batch of quads that holds more than one piece of the
 * HUD. The right gauge comes in one batch of quads with the big lock-on
 * reticle (its brackets at x 148 and 476 of 640, mirrored about the
 * middle, its centre and top and bottom bars) and the CAUTION sign, and by
 * the batch's middle the reticle went out to the right with the gauge.
 * Quads that touch or overlap make one piece. A batch with a centred piece
 * (its middle in the middle 10 % of the screen: the reticle's centre) is
 * the reticle's: its pieces within the middle 60 % stay in the middle
 * (the side brackets at 148..164 and 476..492, the bars, markers that
 * come and go, CAUTION) and the rest go to their side (the gauge). In any
 * other batch every piece goes to the side its own middle is on: a lone
 * piece of the ring round the portrait (its top, as an item's picture
 * shows) reached into the middle 60 % and stayed there, apart from the
 * ring. Per vertex, in hud_vertex_anchor, when the pieces differ. */
static void hud_split_quads(uint32_t base, uint32_t stride, uint32_t first, uint32_t count, int rtw)
{
    enum { Q = HUD_SPLIT_MAX / 4 };
    float qb[Q][4], gb[Q][4], side[Q];
    int group[Q], nq = (int)(count / 4);
    bool differ = false;

    for (int i = 0; i < nq; i++) {
        hud_sprite(base, stride, first + 4 * (uint32_t)i, 4, qb[i]);
        group[i] = i;
    }
    for (bool joined = true; joined;) {         /* join touching quads into pieces */
        joined = false;
        for (int i = 0; i < nq; i++)
            for (int j = i + 1; j < nq; j++)
                if (group[i] != group[j] && qb[i][0] <= qb[j][2] + 1.0f && qb[j][0] <= qb[i][2] + 1.0f &&
                    qb[i][1] <= qb[j][3] + 1.0f && qb[j][1] <= qb[i][3] + 1.0f) {
                    int from = group[j], to = group[i];
                    for (int m = 0; m < nq; m++)
                        if (group[m] == from)
                            group[m] = to;
                    joined = true;
                }
    }
    for (int g = 0; g < nq; g++)
        gb[g][0] = gb[g][1] = 1e9f, gb[g][2] = gb[g][3] = -1e9f;
    for (int i = 0; i < nq; i++)
        for (int c = 0; c < 2; c++) {
            gb[group[i]][c] = SDL_min(gb[group[i]][c], qb[i][c]);
            gb[group[i]][c + 2] = SDL_max(gb[group[i]][c + 2], qb[i][c + 2]);
        }
    bool reticle = false;
    float w = (float)rtw;
    for (int g = 0; g < nq; g++) {
        float mid = (gb[g][0] + gb[g][2]) * 0.5f;
        reticle |= gb[g][2] >= gb[g][0] && mid >= w * 0.45f && mid <= w * 0.55f;
    }
    for (int g = 0; g < nq; g++)
        if (gb[g][2] >= gb[g][0])
            side[g] = reticle && gb[g][0] >= w * 0.2f && gb[g][2] <= w * 0.8f ? 0.0f
                                                                           : hud_side(gb[g][0], gb[g][2], rtw);
    for (int i = 1; i < nq; i++)
        differ |= side[group[i]] != side[group[0]];
    if (!differ)
        return;
    for (int i = 0; i < nq; i++)
        for (int v = 0; v < 4; v++)
            hud_vertex_anchor[4 * i + v] = side[group[i]];
    hud_split = true;
}

static void hud_squeeze(bool quads, uint32_t base, uint32_t stride, uint32_t first, uint32_t count, float *k,
                        float *anchor)
{
    float b[4];
    int rtw, rth;

    *k = 1.0f;
    *anchor = 0.0f;
    hud_split = hud_doors = false;
    bool frame_first = hud_frame_draws++ == 0;
    if (!hud_sprite(base, stride, first, count, b))
        return;
    target_size(&rtw, &rth);
    if (b[0] <= 0.5f && b[2] >= (float)rtw - 1.5f) {
        uint32_t c = (st.vshader & 0x040) ? MEM32(base + first * stride + 16) : 0xFFFFFFFFu;
        /* The frame itself, drawn back from a copy: a stage reads one of the
         * game's render targets. The Rocket Dash draws the scene into a
         * 512x384 target and back over the screen through a bump map (the
         * heat haze); squeezed as a picture, the whole view went 4:3 for the
         * length of the dash, and as a backdrop it could have taken the HUD
         * with it. It is already the wide view: as it is, and no menu. */
        for (int s = 0; s < 4; s++)
            if (st.tex[s] && is_render_target(MEM32(st.tex[s] + 4))) {
                *k = 1.0f;
                return;
            }
        bool dark = (c & 0xFF) < 0x40 && ((c >> 8) & 0xFF) < 0x40 && ((c >> 16) & 0xFF) < 0x40;
        /* A backdrop (hud_backdrop_run) is textured or dark: an
         * untextured light one is a flash in play. A dark one whose alpha
         * fell since the frame before is a fade from black (a stage
         * starts with one over its first 20 frames, the HUD under it):
         * not a menu's dimming, which holds still, so the HUD goes to the
         * edges as the fade starts, not when it ends (it jumped there in
         * view). A fade to black stays a backdrop: menus end with one.
         * A dark one that lets the picture through (alpha under 0xF0) is a
         * dimming, not a menu's backdrop either: the tutorial and dialogue
         * panel (the left gauge turns into it) dims the screen and is HUD,
         * and taken for a menu after 20 frames it jumped in view from the
         * left edge back to the 4:3 layout. The map (White) dims at alpha
         * 0xC0 and is centred, so it stays where it is without. A
         * textured one added on (destination blend ONE) or translucent is
         * a glow over the play screen, not a menu's picture: looking up at
         * the sky took the HUD back to 4:3. */
        bool fade = false, opaque = (c >> 24) >= 0xF0;
        bool glow = st.tex[0] && RS(RS_ALPHABLENDENABLE) && (RS(RS_DESTBLEND) == 1 || !opaque);
        if (!st.tex[0] && dark && b[1] <= 0.5f && b[3] >= (float)rth - 1.5f) {
            int alpha = (int)(c >> 24);
            fade = hud_dark_before >= 0 && alpha < hud_dark_before;
            hud_dark_frame = alpha;
        }
        if (b[1] <= 0.5f && b[3] >= (float)rth - 1.5f && !hud_backdrop_frame && !fade && !glow &&
            (st.tex[0] || (dark && opaque))) {
            hud_backdrop_frame = true;
            snprintf(hud_menu_why, sizeof hud_menu_why, "a full-screen sprite, %u vertices, texture %08x, color %08x",
                     count, st.tex[0] ? MEM32(st.tex[0] + 4) : 0u, c);
        }
        /* As wide as the screen: a fade or a flat backdrop (untextured)
         * stays as it is and fills the wider screen. A picture (textured:
         * the boot logos, which are full-screen quads with the logo in the
         * middle of their texture, the title's art) is narrowed like the
         * rest, keeping its shape, with the sides dark. */
        if (!st.tex[0]) {
            *k = 1.0f;
            return;
        }
        *k = (4.0f / 3.0f) / gvr_widescreen_ratio();
        /* The first draw of the frame and the whole screen (a loading
         * screen's picture): the game clears nothing first, and the strips
         * beside the narrowed picture kept whatever an earlier screen left
         * there. They are cleared to black, as the window's bars are. */
        if (frame_first && b[1] <= 0.5f && b[3] >= (float)rth - 1.5f)
            gvr_gfx_clear(0xF0u, 0xFF000000u, 1.0f, 0);
        /* Drawn over the frame instead: the loading screen's picture is two
         * halves that slide shut over the title, which the game goes on
         * drawing under them, and open again over the stage. The strips
         * showed the title beside the closed picture. They are covered in
         * black as far as the picture covers its part (submit_draw). */
        hud_doors = opaque && RS(RS_ALPHABLENDENABLE) && RS(RS_SRCBLEND) == 0x302 && RS(RS_DESTBLEND) == 0x303;
        return;
    }
    *k = (4.0f / 3.0f) / gvr_widescreen_ratio();
    /* HUD Edges, in play (not a menu): each draw goes out to the side its
     * middle is on. GunValkyrie's HUD is a few 2D draws, each a batch of
     * one gauge's pieces from the HUD atlas (the left gauge with its blue
     * tube, the right one, the red bar), and they reach into the screen's
     * middle band, so Orta's rule (a sprite wholly in the top or bottom
     * third, then by thirds across) moved only the small pipe at the left.
     * By its middle, a whole gauge moves together; what is centred (the
     * CAUTION sign, text boxes) stays. */
    if (gvr_settings_get()->hud_edges && hud_edges_here()) {
        float inside;
        *anchor = hud_side(b[0], b[2], rtw);
        /* A panel from the top of the screen to the bottom is a menu's (the
         * options screen's two, x 18..526 and 251..622 of 640): it stays,
         * and so does what is drawn in it. The HUD in play never spans the
         * height. */
        bool menu_panel = b[1] <= 1.0f && b[3] >= (float)rth - 1.0f, in_panel = false;
        if (menu_panel)
            hud_menu_panels = true;
        /* After one, the whole screen is the menu: its items (a batch that
         * reaches past both panels for a few frames as the cursor moves)
         * stay too. */
        menu_panel |= hud_menu_panels;
        if (menu_panel)
            *anchor = 0.0f;
        /* What lies inside a panel goes with it, whole. A menu's panel is not placed piece by piece either: the options
         * screen's right one is two quads, and its right quad went out to
         * the edge on its own. */
        if (!menu_panel && hud_in_panel(b, &inside)) {
            *anchor = inside;
            in_panel = true;
        }
        if (!in_panel && quads && !menu_panel)
            hud_split_quads(base, stride, first, count, rtw);
        if (!in_panel && !hud_split && hud_panel_count < HUD_PANELS &&
            (b[2] - b[0] > (float)rtw * 0.4f || (*anchor == 0.0f && b[2] - b[0] > (float)rtw * 0.25f))) {
            memcpy(hud_panels[hud_panel_count].box, b, sizeof hud_panels[0].box);
            hud_panels[hud_panel_count++].side = *anchor;
        }
    }
    {   /* GVR_HUD_LOG=frame, or an F12 capture: each HUD draw's bounds and side */
        static int n;
        const char *at = SDL_getenv("GVR_HUD_LOG");
        if ((at && n < 4000 && gvr_gfx_frame_count() >= (uint64_t)SDL_strtoull(at, NULL, 10)) ||
            gvr_gfx_capturing()) {
            n++;
            SDL_Log("hud: frame %llu, %u vertices, texture %08x, x %.0f..%.0f, y %.0f..%.0f, side %.0f",
                    (unsigned long long)gvr_gfx_frame_count(), count, st.tex[0] ? MEM32(st.tex[0] + 4) : 0u,
                    b[0], b[2], b[1], b[3], *anchor);
            for (uint32_t q = 0; hud_split && q < count; q += 4) {
                float qb[4];
                hud_sprite(base, stride, first + q, 4, qb);
                SDL_Log("hud:   quad %u x %.0f..%.0f y %.0f..%.0f side %.0f", q / 4, qb[0], qb[2], qb[1], qb[3],
                        hud_vertex_anchor[q]);
            }
        }
    }
}

/* The shared part of every draw: vertices [first, first+count) of stream
 * data at 'base', primitive order given by 'order' (n entries, relative to
 * first). */
/* ── Vertices the game rebuilds ───────────────────────────────────────
 * Frame interpolation pairs a draw with the one drawn from the same vertex
 * data the frame before. GunValkyrie rebuilds its particles and trails
 * (the smoke the enemies shoot up) every frame in vertex buffers it locks
 * and rewrites, or passes them in with DrawVerticesUP: the same place
 * holds other particles next frame, and blended toward them the trails
 * jittered between each other. Such draws, when blended (alpha), are
 * marked no_blend and shown at the game's rate. */
#define LOCKED_MAX 64
static struct { uint32_t vb; uint64_t frame; } locked[LOCKED_MAX];
static int locked_next;

static void note_locked(uint32_t vb)
{
    uint64_t now = gvr_gfx_frame_count();
    for (int i = 0; i < LOCKED_MAX; i++)
        if (locked[i].vb == vb) {
            locked[i].frame = now;
            return;
        }
    locked[locked_next].vb = vb;
    locked[locked_next].frame = now;
    locked_next = (locked_next + 1) % LOCKED_MAX;
}

/* Locked in this frame or the one before (a buffer filled for the next
 * frame's draw). */
static bool locked_lately(uint32_t vb)
{
    uint64_t now = gvr_gfx_frame_count();
    for (int i = 0; vb && i < LOCKED_MAX; i++)
        if (locked[i].vb == vb)
            return locked[i].frame + 2 >= now;
    return false;
}

/* D3DVertexBuffer_Lock(pVB, OffsetToLock, SizeToLock, ppbData, Flags) */
void sub_001A0AF0_enter(void)
{
    d3d_trace_call(0x001A0AF0u, "D3DVertexBuffer_Lock", 5);
    note_locked(MEM32(g_esp + 4));
}

static uint32_t vb_data(void);

/* Whether a draw's vertices come in fours that each make their own quad:
 * every triangle with three different vertices has them in one group of
 * four, as with a quad list, or the HUD's triangle strips of quads joined
 * by repeated indices (whose joining triangles have no area). For HUD
 * Edges, which may then move each quad on its own. */
static bool quads_apart(uint32_t type, const uint32_t *order, uint32_t n, uint32_t count)
{
    uint32_t step, size;

    if (count < 8 || count % 4 || count > HUD_SPLIT_MAX)
        return false;
    switch (type) {
    case 5: step = 3, size = 3; break;          /* triangle list */
    case 6: step = 1, size = 3; break;          /* triangle strip */
    case 8: step = 4, size = 4; break;          /* quad list */
    default: return false;
    }
    for (uint32_t i = 0; i + size <= n; i += step) {
        uint32_t v[4];
        for (uint32_t j = 0; j < size; j++) {
            v[j] = order ? order[i + j] : i + j;
            if (v[j] >= count)
                return false;
        }
        if (size == 3 && (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]))
            continue;                           /* no area: joins two quads */
        for (uint32_t j = 1; j < size; j++)
            if (v[j] / 4 != v[0] / 4)
                return false;
    }
    return true;
}

static void submit_draw(uint32_t type, uint32_t base, uint32_t stride, uint32_t first, uint32_t count,
                        const uint32_t *order, uint32_t n)
{
    static gvr_vertex *vbuf;
    static uint32_t *ibuf, vcap, icap;
    gvr_draw d;
    bool pre;
    uint32_t ni;
    const gvr_vsh_program *gpu_p = NULL;    /* the program, when it runs on the GPU */
    static gvr_gpu_fvf gpu_f;
    bool fvf_on_gpu = false;                /* or the fixed-function vertices do */
    bool cpu_too = true;                    /* and the CPU makes the vertices as well */
    float hud_k, hud_at;                    /* a HUD sprite's squeeze, on a wider screen, and about where */

    state_init();
    hud_squeeze(quads_apart(type, order, n, count), base, stride, first, count, &hud_k, &hud_at);
    if (count > vcap) {
        vcap = count * 2;
        vbuf = SDL_realloc(vbuf, vcap * sizeof *vbuf);
    }
    if (n * 6 > icap) {
        icap = n * 6;
        ibuf = SDL_realloc(ibuf, icap * sizeof *ibuf);
    }
    if (st.vshader & 1) {
        gvr_vsh_program *p = find_program(st.vshader);
        if (!p) {
            static int warned;
            if (!warned++)
                SDL_Log("d3d: vertex shader 0x%08x was never created through CreateVertexShader", st.vshader);
            draws_dropped++;
            return;
        }
        {
            Uint64 t = SDL_GetTicksNS();
            if (use_gpu_vsh(p)) {
                gpu_p = p;
                /* A capture keeps the CPU's vertices too, to log and to
                 * draw the frame both ways (GVR_CAPTURE_CPUVSH); so does a
                 * program whose own shader's pipelines are still being
                 * made, drawn from them meanwhile (renderer.c, settled).
                 * A point list is drawn on the GPU alone (its squares are
                 * made there; the CPU's vertices are points): its draws
                 * wait for its pipelines instead. */
                cpu_too = gvr_gfx_capturing() || (type != 1 && gvr_gfx_vsh_needs_cpu(p->gpu_program));
            }
            if (cpu_too)
                fetch_vsh(p, base, stride, first, count, vbuf);
            perf_ns[PERF_VSH] += SDL_GetTicksNS() - t;
            {   /* Why the CPU ran vertex programs, every 5 s (the battery
                 * and the game thread's time: only some of it is needed) */
                static uint64_t why[5], last;
                if (cpu_too)
                    why[type == 1 ? 0 : p->writes_constants ? 1 : !gpu_p ? 2
                        : gvr_gfx_capturing() ? 3 : 4] += count;
                if (gvr_gfx_frame_count() >= last + 300) {
                    last = gvr_gfx_frame_count();
                    if (why[0] + why[1] + why[2] + why[3] + why[4])
                        SDL_Log("d3d: vertex-program vertices made on the CPU in 300 frames: %llu point lists, "
                                "%llu programs that write constants, %llu with the GPU's off or unable, "
                                "%llu for a capture, %llu while their own pipeline is made (or one of them)",
                                (unsigned long long)why[0], (unsigned long long)why[1], (unsigned long long)why[2],
                                (unsigned long long)why[3], (unsigned long long)why[4]);
                    SDL_memset(why, 0, sizeof why);
                }
            }
        }
        pre = false;
        {   /* How many program draws also have a pixel shader (not drawn yet). */
            static uint32_t draws, with_ps;
            static uint64_t last;
            draws++;
            with_ps += st.pshader != 0;
            if (gvr_gfx_frame_count() >= last + 300) {
                SDL_Log("d3d: %u vertex-program draws, %u with a pixel shader", draws, with_ps);
                draws = with_ps = 0;
                last = gvr_gfx_frame_count();
            }
        }
    } else if (type != 1 && hud_k == 1.0f && gvr_settings_get()->gpu_fixed &&
               !gvr_gfx_vertex_shader_failed(true) &&
               fvf_on_gpu_job(base, stride, first, count, &gpu_f)) {
        fvf_on_gpu = true;
        pre = (gpu_f.u.layout0[2] & GVR_FVF_PRE) != 0;
        cpu_too = gvr_gfx_capturing();
        if (cpu_too)
            timed_fvf(st.vshader, base, stride, first, count, vbuf, &pre);
    } else if (!timed_fvf(st.vshader, base, stride, first, count, vbuf, &pre)) {
        static int warned;
        if (!warned++)
            SDL_Log("d3d: FVF 0x%x not handled", st.vshader);
        draws_dropped++;
        return;
    } else if (hud_k != 1.0f) {
        for (uint32_t i = 0; i < count; i++) {  /* clip space: the middle 0, the edges -w and w */
            float at = (hud_split ? hud_vertex_anchor[i] : hud_at) * vbuf[i].pos[3];
            vbuf[i].pos[0] = at + (vbuf[i].pos[0] - at) * hud_k;
        }
    }
    fill_draw_state(&d, pre);
    /* A 2D draw narrowed into the middle of a wider screen (not sent out
     * to an edge) is clipped to the 4:3 picture there, as the Xbox's
     * screen clipped it: the HUD's pipe at x -112..112 is half off a 4:3
     * screen, and showed whole in the strip beside a loading screen. */
    if (hud_k != 1.0f && hud_at == 0.0f && !hud_split) {
        int rtw, rth;
        target_size(&rtw, &rth);
        d.scissor[0] = (int16_t)SDL_floorf((float)rtw * 0.5f * (1.0f - hud_k));
        d.scissor[1] = 0;
        d.scissor[2] = (int16_t)SDL_ceilf((float)rtw * 0.5f * (1.0f + hud_k));
        d.scissor[3] = (int16_t)rth;
    }
    d.no_blend = d.ps.blend_enable && (base != vb_data() || locked_lately(st.vb));
    {   /* GVR_CAPTURE=frame: the render-state table around fog, once. */
        static long long cap = -2;
        if (cap == -2)
            cap = getenv("GVR_CAPTURE") ? atoll(getenv("GVR_CAPTURE")) : -1;
        if (cap >= 0 && gvr_gfx_frame_count() == (uint64_t)cap) {
            cap = -1;
            for (int r = 76; r < 124; r += 8)
                SDL_Log("capture: RS[%d..] %08x %08x %08x %08x %08x %08x %08x %08x", r, RS(r), RS(r + 1),
                        RS(r + 2), RS(r + 3), RS(r + 4), RS(r + 5), RS(r + 6), RS(r + 7));
        }
    }
    {   /* GVR_PS_DEBUG=frame: describe the pixel-shader draws of that frame. */
        static long dbg = -2;
        if (dbg == -2) {
            const char *e = getenv("GVR_PS_DEBUG");
            dbg = e ? atol(e) : -1;
        }
        if (dbg >= 0 && (long)gvr_gfx_frame_count() == dbg && st.pshader && cpu_too) {
            SDL_Log("ps draw: ps 0x%08x vs 0x%08x %u verts; v0 diffuse %08x spec %08x",
                    st.pshader, st.vshader, count, vbuf[0].diffuse, vbuf[0].specular);
            for (int s = 0; s < 4; s++) {
                gvr_xtex_info ti;
                gvr_xtex_describe(d.tex[s].format_word, d.tex[s].size_word, &ti);
                if (d.tex[s].data && ti.known && ti.width <= 1024 && ti.height <= 1024) {
                    /* Save the decoded texture as ps_tex_<address>.bmp. */
                    uint8_t *rgba = SDL_malloc((size_t)ti.width * ti.height * 4);
                    if (rgba) {
                        char name[64];
                        SDL_Surface *sf;
                        gvr_xtex_decode(&ti, (const uint8_t *)XBOX_PTR(d.tex[s].data | 0x80000000u), rgba);
                        sf = SDL_CreateSurfaceFrom((int)ti.width, (int)ti.height, SDL_PIXELFORMAT_RGBA32,
                                                   rgba, (int)ti.width * 4);
                        snprintf(name, sizeof name, "ps_tex_%08x.bmp", d.tex[s].data);
                        if (sf) { SDL_SaveBMP(sf, name); SDL_DestroySurface(sf); }
                        SDL_free(rgba);
                    }
                }
                SDL_Log("  T%d: data %08x %s %ux%u pitch %u scale %g,%g tc %g,%g,%g,%g "
                        "c0 %.2f,%.2f,%.2f,%.2f c1 %.2f,%.2f,%.2f,%.2f",
                        s, d.tex[s].data, d.tex[s].data ? gvr_xtex_format_name(ti.format) : "-",
                        ti.width, ti.height, ti.pitch, d.ff.tc_scale[s][0], d.ff.tc_scale[s][1],
                        vbuf[0].tc[s][0], vbuf[0].tc[s][1], vbuf[0].tc[s][2], vbuf[0].tc[s][3],
                        d.ff.ps_c0[s][0], d.ff.ps_c0[s][1], d.ff.ps_c0[s][2], d.ff.ps_c0[s][3],
                        d.ff.ps_c1[s][0], d.ff.ps_c1[s][1], d.ff.ps_c1[s][2], d.ff.ps_c1[s][3]);
            }
        }
    }
    if (type == 1 && gpu_p && !cpu_too) {
        /* A point list's squares made by the vertex shader: four vertices
         * a point, numbered point * 4 + corner (shaders/vsh.vert). The
         * CPU ran each particle's program and made its square (20-120
         * thousand vertices a second in Orta's episode 1 on the RP6). */
        static uint32_t *qi, qcap;
        gvr_gpu_vsh g;
        if (n > qcap) {
            qcap = n * 2;
            qi = SDL_realloc(qi, qcap * 6 * sizeof *qi);
        }
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = order[i] << 2;
            qi[i * 6 + 0] = v;     qi[i * 6 + 1] = v | 1; qi[i * 6 + 2] = v | 2;
            qi[i * 6 + 3] = v | 1; qi[i * 6 + 4] = v | 3; qi[i * 6 + 5] = v | 2;
        }
        vsh_gpu_job(gpu_p, base, stride, first, count, &g);
        g.points = RS(RS_POINTSPRITEENABLE) ? 2 : 1;
        g.point_min = lf(RS(RS_POINTSIZE_MIN));
        g.point_max = lf(RS(RS_POINTSIZE_MAX));
        g.point_vp[0] = d.viewport[2] > 0.0f ? d.viewport[2] : 1.0f;
        g.point_vp[1] = d.viewport[3] > 0.0f ? d.viewport[3] : 1.0f;
        d.ps.topology = 0;
        d.ps.cull = 0;
        gvr_gfx_draw_vsh(&d, &g, count * 4, qi, n * 6, NULL);
        draws_drawn++;
        return;
    }
    if (type == 1) {
        draw_points(&d, vbuf, order, n);
        return;
    }
    ni = build_indices(type, order, n, ibuf, &d.ps.topology);
    if (gpu_p) {
        gvr_gpu_vsh g;
        vsh_gpu_job(gpu_p, base, stride, first, count, &g);
        gvr_gfx_draw_vsh(&d, &g, count, ibuf, ni, cpu_too ? vbuf : NULL);
    } else if (fvf_on_gpu) {
        if (!gvr_gfx_draw_fvf(&d, &gpu_f, count, ibuf, ni, cpu_too ? vbuf : NULL)) {
            if (!cpu_too)
                timed_fvf(st.vshader, base, stride, first, count, vbuf, &pre);
            gvr_gfx_set_draw_source((const void *)XBOX_PTR(base + first * stride));
            gvr_gfx_draw(&d, vbuf, count, ibuf, ni);
        }
    } else {
        /* The game's vertex data, so interpolation can find this draw in
         * the next frame. */
        gvr_gfx_set_draw_source((const void *)XBOX_PTR(base + first * stride));
        gvr_gfx_draw(&d, vbuf, count, ibuf, ni);
        if (hud_doors) {
            /* The same picture as wide as the screen and black, clipped to
             * the strip at each side: its own alpha and pipeline. */
            int rtw, rth;
            int16_t in[2] = { d.scissor[0], d.scissor[2] };
            target_size(&rtw, &rth);
            for (uint32_t i = 0; i < count; i++) {
                vbuf[i].pos[0] /= hud_k;
                vbuf[i].diffuse &= 0xFF000000u;
            }
            d.no_blend = true;
            for (int side = 0; side < 2; side++) {
                d.scissor[0] = side ? in[1] : 0;
                d.scissor[2] = side ? (int16_t)rtw : in[0];
                gvr_gfx_draw(&d, vbuf, count, ibuf, ni);
            }
        }
    }
    draws_drawn++;
}

/* After a draw: the normal of its last vertex, if it streamed one, is what
 * the hardware now holds (see latched_normal). */
static void latch_normal(uint32_t base, uint32_t stride, uint32_t first, const uint32_t *order, uint32_t n)
{
    uint32_t vi = first + order[n - 1];

    if (st.vshader & 1) {
        const gvr_vsh_program *p = find_program(st.vshader);
        const gvr_vsh_input *in = p ? &p->input[2] : NULL;
        uint32_t s, sb, ss;
        float v[4];
        if (!in || !in->present)
            return;
        s = in->stream & 15;
        sb = s ? (st.vbs[s] ? MEM32(st.vbs[s] + 4) | 0x80000000u : 0) : base;
        ss = s ? st.strides[s] : stride;
        if (!sb)
            return;
        gvr_vsh_fetch(in->type, (const uint8_t *)XBOX_PTR(sb + vi * ss + in->offset), v);
        memcpy(latched_normal, v, sizeof latched_normal);
    } else {
        fvf_layout l;
        if (!layout_fvf(st.vshader, &l) || !l.has_normal)
            return;
        if (!stride)
            stride = l.size;
        for (int c = 0; c < 3; c++)
            latched_normal[c] = f32(base + vi * stride + l.normal_off + 4 * c);
    }
}

static void submit(uint32_t type, uint32_t base, uint32_t stride, uint32_t first, uint32_t count,
                   const uint32_t *order, uint32_t n)
{
    Uint64 t = SDL_GetTicksNS();
    submit_draw(type, base, stride, first, count, order, n);
    if (n)
        latch_normal(base, stride, first, order, n);
    perf_ns[PERF_DRAWS] += SDL_GetTicksNS() - t;
}

static uint32_t *sequential(uint32_t n)
{
    static uint32_t *seq, cap;
    if (n > cap) {
        cap = n * 2;
        seq = SDL_realloc(seq, cap * sizeof *seq);
        for (uint32_t i = 0; i < cap; i++)
            seq[i] = i;
    }
    return seq;
}

static uint32_t vb_data(void)
{
    /* CPU view of a resource: Data | 0x80000000, as D3D itself computes it. */
    return st.vb ? MEM32(st.vb + 4) | 0x80000000u : 0;
}

/* D3DDevice_DrawVertices(PrimitiveType, StartVertex, VertexCount) */
void sub_0019F420(void)
{
    draws_called++;
    uint32_t type = MEM32(g_esp + 4), start = MEM32(g_esp + 8), n = MEM32(g_esp + 12);
    if (vb_data() && n)
        submit(type, vb_data(), st.stride, start, n, sequential(n), n);
    g_esp += 4 + 12;
}

/* The smallest and largest of n 16-bit indices: eight at a time with SSE2
 * (signed 16-bit min/max on values offset by 0x8000), the rest one by one. */
static void index_range(const uint16_t *idx, uint32_t n, uint32_t *lo, uint32_t *hi)
{
    uint32_t i = 0, l = 0xFFFF, h = 0;
#ifdef HAVE_SSE2
    if (n >= 16) {
        const __m128i bias = _mm_set1_epi16((short)0x8000);
        __m128i vl = _mm_set1_epi16(0x7FFF), vh = _mm_set1_epi16((short)0x8000);
        uint16_t a[8], b[8];
        for (; i + 8 <= n; i += 8) {
            __m128i v = _mm_xor_si128(_mm_loadu_si128((const __m128i *)(idx + i)), bias);
            vl = _mm_min_epi16(vl, v);
            vh = _mm_max_epi16(vh, v);
        }
        _mm_storeu_si128((__m128i *)a, _mm_xor_si128(vl, bias));
        _mm_storeu_si128((__m128i *)b, _mm_xor_si128(vh, bias));
        for (int k = 0; k < 8; k++) {
            l = a[k] < l ? a[k] : l;
            h = b[k] > h ? b[k] : h;
        }
    }
#endif
    for (; i < n; i++) {
        l = idx[i] < l ? idx[i] : l;
        h = idx[i] > h ? idx[i] : h;
    }
    *lo = l;
    *hi = h;
}

/* D3DDevice_DrawIndexedVertices(PrimitiveType, VertexCount, pIndexData):
 * 16-bit indices, offset by SetIndices' BaseVertexIndex. */
void sub_0019F4C0(void)
{
    draws_called++;
    uint32_t type = MEM32(g_esp + 4), n = MEM32(g_esp + 8), pidx = MEM32(g_esp + 12);
    static uint32_t *order, cap;
    uint32_t lo = 0xFFFFFFFFu, hi = 0;

    if (vb_data() && n && pidx) {
        /* Through a plain pointer, not MEM16 (volatile), so these loops
         * vectorize: this was one of the larger costs on the game thread. */
        const uint16_t *idx = (const uint16_t *)XBOX_PTR(pidx);
        uint32_t base = st.base_vertex, ilo = 0xFFFF, ihi = 0;
        if (n > cap) {
            cap = n * 2;
            order = SDL_realloc(order, cap * sizeof *order);
        }
        index_range(idx, n, &ilo, &ihi);
        lo = ilo + base;
        hi = ihi + base;
        for (uint32_t i = 0; i < n; i++)
            order[i] = (uint32_t)idx[i] - ilo;
        submit(type, vb_data(), st.stride, lo, hi - lo + 1, order, n);
    }
    g_esp += 4 + 12;
}

/* D3DDevice_DrawVerticesUP(PrimitiveType, VertexCount, pVertexStreamZeroData,
 * VertexStreamZeroStride) */
void sub_0019F180(void)
{
    draws_called++;
    uint32_t type = MEM32(g_esp + 4), n = MEM32(g_esp + 8), data = MEM32(g_esp + 12), stride = MEM32(g_esp + 16);
    if (data && n)
        submit(type, data, stride, 0, n, sequential(n), n);
    g_esp += 4 + 16;
}

/* D3DDevice_DrawIndexedVerticesUP(PrimitiveType, VertexCount, pIndexData,
 * pVertexStreamZeroData, VertexStreamZeroStride) */
void sub_0019F2E0(void)
{
    draws_called++;
    uint32_t type = MEM32(g_esp + 4), n = MEM32(g_esp + 8), pidx = MEM32(g_esp + 12);
    uint32_t data = MEM32(g_esp + 16), stride = MEM32(g_esp + 20);
    static uint32_t *order, cap;
    uint32_t hi = 0;

    if (data && n && pidx) {
        if (n > cap) {
            cap = n * 2;
            order = SDL_realloc(order, cap * sizeof *order);
        }
        for (uint32_t i = 0; i < n; i++) {
            order[i] = MEM16(pidx + 2 * i);
            if (order[i] > hi) hi = order[i];
        }
        submit(type, data, stride, 0, hi + 1, order, n);
    }
    g_esp += 4 + 20;
}

/* D3DDevice_SetGammaRamp(Flags, pRamp): BYTE red[256], green[256],
 * blue[256]. JSRF faded its logos with it. */
extern void sub_0019AEE0_gen(void);
void sub_0019AEE0(void)
{
    uint8_t ramp[768];
    WRAP_BEGIN(2);
    if (a[1]) {
        for (uint32_t i = 0; i < 768; i++)
            ramp[i] = MEM8(a[1] + i);
        gvr_gfx_set_gamma(ramp);
    }
    sub_0019AEE0_gen();
}

/* ── Immediate mode: Begin / SetVertexData* / End ────────────────────────
 * JSRF drew its fades and message boxes this way. Attributes are latched
 * per register (D3DVSDE_*); writing the position emits a vertex with the
 * latched attributes, as on the hardware. Positions are interpreted by the
 * current FVF: screen space (XYZRHW) or transformed by the matrices. */

enum { VDE_POSITION = 0, VDE_NORMAL = 2, VDE_DIFFUSE = 3, VDE_SPECULAR = 4, VDE_TEXCOORD0 = 9 };

static struct {
    bool       active;
    uint32_t   type;
    float      diffuse[4], specular[4], tc[4][4];
    gvr_vertex *v;
    uint32_t   n, cap;
} imm;

static void imm_emit(float x, float y, float z, float w)
{
    gvr_vertex *o;
    int rtw, rth;

    if (imm.n == imm.cap) {
        imm.cap = imm.cap ? imm.cap * 2 : 64;
        imm.v = SDL_realloc(imm.v, imm.cap * sizeof *imm.v);
    }
    o = &imm.v[imm.n++];
    memset(o, 0, sizeof *o);
    target_size(&rtw, &rth);
    if ((st.vshader & 0x00E) == 0x004) {
        float iw = w != 0.0f ? 1.0f / w : 1.0f;     /* w carries rhw */
        o->pos[0] = (x / (float)rtw * 2.0f - 1.0f) * iw;
        o->pos[1] = (1.0f - y / (float)rth * 2.0f) * iw;
        o->pos[2] = z * iw;
        o->pos[3] = iw;
    } else {
        float wv[16], wvp[16];
        mat_mul(st.mat[TS_WORLD], st.mat[TS_VIEW], wv);
        mat_mul(wv, st.mat[TS_PROJECTION], wvp);
        for (int c = 0; c < 4; c++)
            o->pos[c] = x * wvp[c] + y * wvp[4 + c] + z * wvp[8 + c] + w * wvp[12 + c];
    }
    o->diffuse = pack_color(imm.diffuse);
    o->specular = pack_color(imm.specular);
    o->fog = 1.0f;
    o->psize = point_size(lf(RS(RS_POINTSIZE)), 0.0f, false);
    for (int s = 0; s < 4; s++) {
        uint32_t set = TS(s, TSS_TEXCOORDINDEX) & 0xFFFF;
        if (set < 4)
            memcpy(o->tc[s], imm.tc[set], sizeof o->tc[s]);
    }
}

static void imm_set(uint32_t reg, float a, float b, float c, float d)
{
    float v[4] = { a, b, c, d };

    if (reg == VDE_POSITION || reg == 0xFFFFFFFFu)
        imm_emit(a, b, c, d);
    else if (reg == VDE_NORMAL)
        memcpy(latched_normal, v, sizeof latched_normal);
    else if (reg == VDE_DIFFUSE)
        memcpy(imm.diffuse, v, sizeof v);
    else if (reg == VDE_SPECULAR)
        memcpy(imm.specular, v, sizeof v);
    else if (reg >= VDE_TEXCOORD0 && reg < VDE_TEXCOORD0 + 4)
        memcpy(imm.tc[reg - VDE_TEXCOORD0], v, sizeof v);
}

/* D3DDevice_Begin(PrimitiveType) */
void sub_0019F7C0(void)
{
    state_init();
    imm.active = true;
    imm.type = MEM32(g_esp + 4);
    imm.n = 0;
    imm.diffuse[0] = imm.diffuse[1] = imm.diffuse[2] = imm.diffuse[3] = 1.0f;
    memset(imm.specular, 0, sizeof imm.specular);
    memset(imm.tc, 0, sizeof imm.tc);
    g_esp += 4 + 4;
}

/* D3DDevice_SetVertexData2f(Register, a, b) */
void sub_0019F720(void)
{
    imm_set(MEM32(g_esp + 4), f32(g_esp + 8), f32(g_esp + 12), 0.0f, 1.0f);
    g_esp += 4 + 12;
}

/* D3DDevice_SetVertexData4f(Register, a, b, c, d) */
void sub_0019F760(void)
{
    imm_set(MEM32(g_esp + 4), f32(g_esp + 8), f32(g_esp + 12), f32(g_esp + 16), f32(g_esp + 20));
    g_esp += 4 + 20;
}

/* D3DDevice_End() */
void sub_0019F800(void)
{
    draws_called++;
    if (imm.active && imm.n) {
        static uint32_t *ibuf, icap;
        gvr_draw d;
        if (imm.n * 6 > icap) {
            icap = imm.n * 6;
            ibuf = SDL_realloc(ibuf, icap * sizeof *ibuf);
        }
        fill_draw_state(&d, (st.vshader & 0x00E) == 0x004);
        d.no_blend = d.ps.blend_enable;     /* immediate mode: made anew each frame */
        hud_frame_draws++;
        if (imm.type == 1)
            draw_points(&d, imm.v, sequential(imm.n), imm.n);
        else
            gvr_gfx_draw(&d, imm.v, imm.n,
                         ibuf, build_indices(imm.type, sequential(imm.n), imm.n, ibuf, &d.ps.topology));
    }
    imm.active = false;
    g_esp += 4;
}

/* ── Warm reboot (src/guest/guest.c) ──────────────────────────────────────
 * The title boots again in place: everything here that remembers a guest
 * address or the library's state goes back to how it was at start-up. The
 * programs found stay: they are kept by their words, not their address. */
void gvr_d3d_reboot(void)
{
    vblank_data = 0;
    memset(backbuffers, 0, sizeof backbuffers);
    nbackbuffers = 0;
    memset(&cur_rt, 0, sizeof cur_rt);
    cur_zformat = 0;
    memset(vsh_shadow, 0, sizeof vsh_shadow);
    memset(vconst, 0, sizeof vconst);
    memset(psconst, 0, sizeof psconst);
    memset(psconst_set, 0, sizeof psconst_set);
    imm.active = false;
    imm.n = 0;
    memset(&st, 0, sizeof st);
    for (int i = 0; i < TS_COUNT; i++)
        ident(st.mat[i]);
}

/* Save states (src/hle/savestate.c): what this file keeps of the device beside
 * guest memory, taken and put back at a Swap. The vertex programs are only
 * checked: a state loads if the same ones exist (none made or freed). */
typedef struct d3d_saved {
    unsigned char st[sizeof st];
    uint32_t vsh_shadow[GVR_VSH_CONSTANTS * 4];
    float vconst[GVR_VSH_CONSTANTS][4], psconst[16][4];
    bool psconst_set[16];
    gvr_surface cur_rt;
    uint32_t cur_zformat;
    uint32_t backbuffers[MAX_BACKBUFFERS];
    int nbackbuffers;
    uint32_t render_targets[RENDER_TARGETS_MAX];
    int render_target_count;
    unsigned char programs[sizeof programs];
} d3d_saved;

size_t gvr_d3d_state_size(void)
{
    return sizeof(d3d_saved);
}

void gvr_d3d_state_save(void *to)
{
    d3d_saved *d = (d3d_saved *)to;

    memcpy(d->st, &st, sizeof st);
    memcpy(d->vsh_shadow, vsh_shadow, sizeof vsh_shadow);
    memcpy(d->vconst, vconst, sizeof vconst);
    memcpy(d->psconst, psconst, sizeof psconst);
    memcpy(d->psconst_set, psconst_set, sizeof psconst_set);
    d->cur_rt = cur_rt;
    d->cur_zformat = cur_zformat;
    memcpy(d->backbuffers, backbuffers, sizeof backbuffers);
    d->nbackbuffers = nbackbuffers;
    memcpy(d->render_targets, render_targets, sizeof render_targets);
    d->render_target_count = render_target_count;
    memcpy(d->programs, programs, sizeof programs);
}

bool gvr_d3d_state_can_load(const void *from)
{
    return memcmp(((const d3d_saved *)from)->programs, programs, sizeof programs) == 0;
}

void gvr_d3d_state_load(const void *from)
{
    const d3d_saved *d = (const d3d_saved *)from;

    memcpy(&st, d->st, sizeof st);
    memcpy(vsh_shadow, d->vsh_shadow, sizeof vsh_shadow);
    memcpy(vconst, d->vconst, sizeof vconst);
    memcpy(psconst, d->psconst, sizeof psconst);
    memcpy(psconst_set, d->psconst_set, sizeof psconst_set);
    cur_rt = d->cur_rt;
    cur_zformat = d->cur_zformat;
    memcpy(backbuffers, d->backbuffers, sizeof backbuffers);
    nbackbuffers = d->nbackbuffers;
    memcpy(render_targets, d->render_targets, sizeof render_targets);
    render_target_count = d->render_target_count;
    imm.active = false;
    imm.n = 0;
    locked_next = 0;
    memset(locked, 0, sizeof locked);
}
