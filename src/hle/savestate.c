/*
 * Save states (GitHub issue 6): F5 saves the game as it is into the
 * current slot, F9 puts it back, F6 and F7 choose the slot (1 to 10). The
 * keys are in F1 > Controls > More. Slots live in memory only, for this run
 * of the game: what they hold is only good in the running process.
 *
 * What a state is. The recompiled game keeps nearly all of itself in guest
 * memory (64 MB of RAM and the contiguous window), so a state is mostly a
 * copy of that, taken with the books of the runtime's allocators
 * (xbox_memory_snapshot_take, patch 0053), plus what lives on the host:
 * the game thread's registers, the mixer's voices, DirectSound's 3D
 * state, the Direct3D shadows in d3d_hle.c and the widescreen's applied
 * squeeze.
 *
 * When. At the top of Direct3DDevice::Swap (d3d_hle.c), on the game
 * thread, which holds the guest CPU there (src/guest/guest.c): no other
 * guest thread runs, each one waits in a kernel call or a host wait.
 *
 * What cannot be saved, and so is checked instead. Each guest thread is a
 * host thread whose C frames hold where it is; the game thread's own frames
 * above Swap are host code too. Putting memory back under them is only
 * right if they stand where they stood when the state was saved:
 *  - the game thread: the same stack pointer and the same return addresses
 *    on its stack, from Swap up (the same call chain: in a mission, the
 *    mission's loop; in a menu, the menu's);
 *  - every other guest thread: waiting at the same kernel call, with the
 *    same stack pointer and return address (CRI's sound and streaming
 *    threads wait there between their passes), and no I/O completion
 *    queued to it;
 *  - the kernel's handle table: the same handles open (no file opened or
 *    closed, no event made or freed, since);
 *  - the same vertex programs made.
 * A state that fails them is not loaded ("can't load here"): it is safe to
 * try. Leaving a mission and starting it again starts new threads' waits
 * and opens new handles, so a state loads in the run of the mission (or
 * menu) it was saved in.
 */

#include "recomp_types.h"

#include "audio/mixer.h"
#include "config.h"
#include "gfx/overlay.h"
#include "input_map.h"
#include "kernel.h"
#include "xbox_memory_layout.h"

#include <SDL3/SDL.h>

#include <stdlib.h>
#include <string.h>

size_t gvr_d3d_state_size(void);
void gvr_d3d_state_save(void *to);
bool gvr_d3d_state_can_load(const void *from);
void gvr_d3d_state_load(const void *from);
size_t gvr_dsound_state_size(void);
void gvr_dsound_state_save(void *to);
void gvr_dsound_state_load(const void *from);
float gvr_widescreen_squeeze_get(void);
void gvr_widescreen_squeeze_set(float k);
void gvr_gfx_forget_textures(void);
uint64_t gvr_gfx_frame_count(void);

#define SLOTS        10
#define MAX_THREADS  32
#define MAX_RETS     256

/* The XBE's code: a return address on the stack points just after a call
 * in it. */
#define CODE_LO      0x00011000u
#define CODE_HI      0x001F0000u

typedef struct regs {
    uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp, seh_ebp, mxcsr;
    double fp_stack[8];
    int fp_top, fp_cmp, df;
    uint16_t fp_control, fp_cc;
    RecompXmm xmm[8];
} regs;

typedef struct slot {
    void *mem;
    size_t mem_bytes;
    regs r;
    uint32_t rets[MAX_RETS];
    int nrets;
    xbox_parked_thread threads[MAX_THREADS];
    int nthreads;
    uint64_t handles;
    void *d3d, *mixer, *dsound;
    float squeeze;
} slot;

static slot slots[SLOTS];
static int cur;                         /* 0..SLOTS-1, shown 1..SLOTS */
static SDL_AtomicInt request;           /* REQ_*, from the main thread */
enum { REQ_NONE, REQ_SAVE, REQ_LOAD };

static void notice(const char *fmt, int n)
{
    char buf[48];
    SDL_snprintf(buf, sizeof buf, fmt, n);
    gvr_overlay_notice(buf);
    SDL_Log("savestate: %s", buf);
}

/* A key of ours (main thread): true when it was one of the four. */
bool gvr_savestate_key(SDL_Scancode sc)
{
    const gvr_binding *b = gvr_input_bindings();

    if (sc == SDL_SCANCODE_UNKNOWN)
        return false;
    if (sc == b[GVR_IN_STATE_SAVE].key)
        SDL_SetAtomicInt(&request, REQ_SAVE);
    else if (sc == b[GVR_IN_STATE_LOAD].key)
        SDL_SetAtomicInt(&request, REQ_LOAD);
    else if (sc == b[GVR_IN_STATE_PREV].key || sc == b[GVR_IN_STATE_NEXT].key) {
        cur = (cur + (sc == b[GVR_IN_STATE_NEXT].key ? 1 : SLOTS - 1)) % SLOTS;
        notice(slots[cur].mem ? "State slot %d" : "State slot %d (empty)", cur + 1);
    } else
        return false;
    return true;
}

static void regs_get(regs *r)
{
    r->eax = g_eax; r->ecx = g_ecx; r->edx = g_edx; r->ebx = g_ebx;
    r->esi = g_esi; r->edi = g_edi; r->ebp = g_ebp; r->esp = g_esp;
    r->seh_ebp = g_seh_ebp; r->mxcsr = g_mxcsr;
    memcpy(r->fp_stack, g_fp_stack, sizeof r->fp_stack);
    r->fp_top = g_fp_top; r->fp_cmp = g_fp_cmp; r->df = g_df;
    r->fp_control = g_fp_control_word; r->fp_cc = g_fp_cc;
    r->xmm[0] = g_xmm0; r->xmm[1] = g_xmm1; r->xmm[2] = g_xmm2; r->xmm[3] = g_xmm3;
    r->xmm[4] = g_xmm4; r->xmm[5] = g_xmm5; r->xmm[6] = g_xmm6; r->xmm[7] = g_xmm7;
}

static void regs_set(const regs *r)
{
    g_eax = r->eax; g_ecx = r->ecx; g_edx = r->edx; g_ebx = r->ebx;
    g_esi = r->esi; g_edi = r->edi; g_ebp = r->ebp; g_esp = r->esp;
    g_seh_ebp = r->seh_ebp; g_mxcsr = r->mxcsr;
    memcpy(g_fp_stack, r->fp_stack, sizeof r->fp_stack);
    g_fp_top = r->fp_top; g_fp_cmp = r->fp_cmp; g_df = r->df;
    g_fp_control_word = r->fp_control; g_fp_cc = r->fp_cc;
    g_xmm0 = r->xmm[0]; g_xmm1 = r->xmm[1]; g_xmm2 = r->xmm[2]; g_xmm3 = r->xmm[3];
    g_xmm4 = r->xmm[4]; g_xmm5 = r->xmm[5]; g_xmm6 = r->xmm[6]; g_xmm7 = r->xmm[7];
}

/* The game thread's call chain: the return addresses on its stack, from
 * the stack pointer to the stack's top (a word in the code just after a
 * call instruction: E8 rel32, FF /2 with a ModRM of 2, 3 or 6 bytes). */
static int call_chain(uint32_t *rets)
{
    uint32_t top = xbox_guest_stack_top(), n = 0;

    for (uint32_t a = g_esp; a + 4 <= top && n < MAX_RETS; a += 4) {
        uint32_t v = MEM32(a);
        if (v < CODE_LO + 8 || v >= CODE_HI)
            continue;
        if (MEM8(v - 5) == 0xE8 || (MEM8(v - 2) == 0xFF && (MEM8(v - 1) & 0x38) == 0x10)
            || (MEM8(v - 3) == 0xFF && (MEM8(v - 2) & 0x38) == 0x10)
            || (MEM8(v - 6) == 0xFF && (MEM8(v - 5) & 0x38) == 0x10))
            rets[n++] = v;
    }
    return (int)n;
}

static void slot_free(slot *s)
{
    free(s->mem);
    free(s->d3d);
    free(s->mixer);
    free(s->dsound);
    memset(s, 0, sizeof *s);
}

/* The other guest threads, each where it waits; false if one has an I/O
 * completion queued (it would be lost or come twice). */
static bool threads_now(xbox_parked_thread *t, int *n)
{
    int k = xbox_guest_threads_parked(t, MAX_THREADS);

    if (k > MAX_THREADS)
        return false;
    *n = k;
    for (int i = 0; i < k; i++)
        if (t[i].apcs)
            return false;
    return true;
}

static void save(void)
{
    slot *s = &slots[cur], n;

    memset(&n, 0, sizeof n);
    if (!threads_now(n.threads, &n.nthreads)) {
        notice("Can't save now: busy, try again", 0);
        return;
    }
    regs_get(&n.r);
    n.nrets = call_chain(n.rets);
    n.handles = xbox_handle_table_fingerprint();
    n.squeeze = gvr_widescreen_squeeze_get();
    n.d3d = malloc(gvr_d3d_state_size());
    n.mixer = malloc(gvr_mixer_state_size());
    n.dsound = malloc(gvr_dsound_state_size());
    n.mem = xbox_memory_snapshot_take(&n.mem_bytes);
    if (!n.mem || !n.d3d || !n.mixer || !n.dsound) {
        slot_free(&n);
        notice("Can't save: out of memory", 0);
        return;
    }
    gvr_d3d_state_save(n.d3d);
    gvr_mixer_state_save(n.mixer);
    gvr_dsound_state_save(n.dsound);
    slot_free(s);
    *s = n;
    SDL_Log("savestate: slot %d: %zu bytes of memory, %d return addresses, %d other threads, frame %llu",
            cur + 1, n.mem_bytes, n.nrets, n.nthreads, (unsigned long long)gvr_gfx_frame_count());
    notice("State %d saved", cur + 1);
}

static const char *cannot_load(const slot *s)
{
    uint32_t rets[MAX_RETS];
    xbox_parked_thread t[MAX_THREADS];
    int n;

    if (g_esp != s->r.esp || call_chain(rets) != s->nrets
        || memcmp(rets, s->rets, s->nrets * sizeof rets[0]))
        return "the game is elsewhere";
    if (!threads_now(t, &n))
        return "busy, try again";
    if (n != s->nthreads)
        return "threads differ";
    for (int i = 0; i < n; i++)
        if (t[i].esp != s->threads[i].esp || t[i].ret != s->threads[i].ret || t[i].site != s->threads[i].site) {
            SDL_Log("savestate: thread %d waits at esp %08x ret %08x site %x, saved at %08x %08x %x", i,
                    t[i].esp, t[i].ret, t[i].site, s->threads[i].esp, s->threads[i].ret, s->threads[i].site);
            return "a thread is elsewhere";
        }
    if (xbox_handle_table_fingerprint() != s->handles)
        return "files or events differ";
    if (!gvr_d3d_state_can_load(s->d3d))
        return "shaders differ";
    return NULL;
}

static void load(void)
{
    slot *s = &slots[cur];
    const char *why;

    if (!s->mem) {
        notice("State %d is empty", cur + 1);
        return;
    }
    why = cannot_load(s);
    if (why) {
        char buf[48];
        SDL_snprintf(buf, sizeof buf, "Can't load here: %s", why);
        gvr_overlay_notice(buf);
        SDL_Log("savestate: slot %d: %s", cur + 1, buf);
        return;
    }
    if (!xbox_memory_snapshot_restore(s->mem, s->mem_bytes)) {
        notice("State %d did not load", cur + 1);
        return;
    }
    regs_set(&s->r);
    gvr_d3d_state_load(s->d3d);
    gvr_mixer_state_load(s->mixer);
    gvr_dsound_state_load(s->dsound);
    gvr_widescreen_squeeze_set(s->squeeze);
    gvr_gfx_forget_textures();
    SDL_Log("savestate: slot %d loaded at frame %llu", cur + 1, (unsigned long long)gvr_gfx_frame_count());
    notice("State %d loaded", cur + 1);
}

/* Test runs: GVR_SAVESTATE_SCRIPT="frame:save,frame:load,..." */
static void script(void)
{
    static const char *at;
    static bool read;
    uint64_t f = gvr_gfx_frame_count();

    if (!read) {
        read = true;
        at = SDL_getenv("GVR_SAVESTATE_SCRIPT");
    }
    while (at && *at) {
        char *end;
        uint64_t when = SDL_strtoull(at, &end, 10);
        if (when > f || *end != ':')
            break;
        SDL_SetAtomicInt(&request, end[1] == 's' ? REQ_SAVE : REQ_LOAD);
        at = SDL_strchr(end, ',');
        at = at ? at + 1 : NULL;
    }
}

/* The top of Swap, on the game thread holding the guest CPU. */
void gvr_savestate_frame(void)
{
    int r;

    script();
    r = SDL_GetAtomicInt(&request);
    if (r == REQ_NONE || !SDL_CompareAndSwapAtomicInt(&request, r, REQ_NONE))
        return;
    if (r == REQ_SAVE)
        save();
    else
        load();
}
