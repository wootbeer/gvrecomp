/*
 * CRI ADX (the music and voice middleware): its lock as the Xbox kept it,
 * and its idle thread.
 *
 * From Concept of Love (JSRF): GunValkyrie links the same CRI build (ADXT
 * 7.58, SJ 6.02, Jan 18 2002), and each function here is JSRF's,
 * instruction for instruction, at GunValkyrie's address
 * (tools/xbe_match.py). CRI's data sits the same way: the lock's nesting
 * count at 0x00270694 (JSRF 0x0025EFA0), the idle thread's count +8, the
 * server and decoder pass counts +0xC and +0x10, the idle thread's stop
 * flag +0x20.
 *
 * CRI's LOCK (0x00140120) and UNLOCK (0x00140160) keep that nesting count.
 * The outermost LOCK saves the thread's priority, raises it and resumes a
 * helper thread; the outermost UNLOCK suspends the helper and restores the
 * priority. On the Xbox's one CPU, with its strict priority scheduler,
 * that keeps CRI's server and worker threads off the CPU while the count
 * is up. Nothing ties a LOCK to the thread that took it, and CRI does
 * unlock on another thread than the one that locked.
 *
 * Here src/guest/guest.c turns xboxrecomp's guest CPU lock on, so one
 * guest thread runs at a time and gives the CPU up only at a kernel call
 * (JSRF found that host mutexes held from LOCK to UNLOCK deadlock: CRI
 * unlocks on other threads). But the outermost LOCK's own work is three
 * kernel calls (get and set the priority, resume the helper), made before
 * the count goes up, and each gave the CPU away: a vblank server pass that
 * had just checked a stream handle was in use stopped there, the game
 * thread destroyed the handle (zeroing it), and the pass went on to divide
 * by its zeroed buffer size (0x00144113, starting a new game). On the
 * console the raised priority meant nothing else ran. So LOCK and UNLOCK
 * here keep the count and nothing else: no kernel call, no thread switch
 * inside a LOCK. The host's priorities mean nothing under the guest CPU
 * lock, and the helper is CRI's idle thread (0x00140200, created
 * suspended), which only counts; CRI's finalize resumes it itself to end
 * it.
 *
 * Concept of Love's volume sliders for CRI's streams (music, voices) are
 * left out: this tree's settings have no such sliders yet.
 */

#include "recomp_types.h"

#include <SDL3/SDL.h>

int guest_cpu_yield_begin(void);
void xbox_guest_park_note(uint32_t site);   /* patch 0053 (save states) */
void guest_cpu_yield_end(int held);

extern void sub_00145A50_gen(void);
extern void sub_00145AB0_gen(void);
extern void sub_00145AD0_gen(void);
extern void sub_00140200_gen(void);

#define CRI_LOCK_COUNT    0x00270694u   /* CRI's own nesting count */
#define CRI_IDLE_COUNT    0x0027069Cu   /* the idle thread's loop count */
#define CRI_SERVER_PASSES 0x002706A0u
#define CRI_DECODER_PASSES 0x002706A4u
#define CRI_IDLE_STOP     0x002706B4u   /* set: the idle thread ends */

static SDL_ThreadID pass_tid;           /* the thread running a pass, 0: none */
static int pass_depth;
static uint32_t last_lock_from;
static SDL_ThreadID last_lock_tid, last_unlock_tid;

/* Every 10 s, how often CRI's threads ran. Its two server threads each run
 * once per vblank and share one counter (~1200 per 10 s); each wakes the
 * decoder, which runs at most once per wake-up. Music needs more than 43
 * decoder passes a second (each makes at most 1024 samples of 44.1 kHz). */
static void report_passes(void)
{
    static uint64_t next;
    static uint32_t last_server, last_worker;
    uint64_t now = SDL_GetTicks();
    uint32_t server, worker;

    if (now < next)
        return;
    server = MEM32(CRI_SERVER_PASSES);
    worker = MEM32(CRI_DECODER_PASSES);
    if (next)
        SDL_Log("cri: last 10 s: %u server passes, %u decoder passes",
                server - last_server, worker - last_worker);
    last_server = server;
    last_worker = worker;
    next = now + 10000;
}

static void run_pass(void (*pass)(void))
{
    SDL_ThreadID me = SDL_GetCurrentThreadID();

    if (pass_depth++ == 0)
        pass_tid = me;
    pass();
    if (--pass_depth == 0)
        pass_tid = 0;
}

/* For a freeze report. */
void gvr_cri_report(void)
{
    SDL_Log("cri lock: count %d; pass running on thread %llu; last LOCK on thread %llu from 0x%08x, "
            "last UNLOCK on thread %llu", (int32_t)MEM32(CRI_LOCK_COUNT), (unsigned long long)pass_tid,
            (unsigned long long)last_lock_tid, last_lock_from, (unsigned long long)last_unlock_tid);
}

/* CRI LOCK: the nesting count only (above). */
void sub_00140120(void)
{
    last_lock_tid = SDL_GetCurrentThreadID(), last_lock_from = MEM32(g_esp);
    report_passes();
    MEM32(CRI_LOCK_COUNT) += 1;
    g_esp += 4;
}

/* CRI UNLOCK: the nesting count only. */
void sub_00140160(void)
{
    MEM32(CRI_LOCK_COUNT) -= 1;
    last_unlock_tid = SDL_GetCurrentThreadID();
    g_esp += 4;
}

/* Server pass of one level, cdecl (Level): runs that level's registered
 * callbacks. */
void sub_00145A50(void)
{
    run_pass(sub_00145A50_gen);
}

/* The two vblank servers' passes: each runs one registered callback
 * (0x00270D78 and 0x00270D80, with their arguments next to them). */
void sub_00145AB0(void)
{
    run_pass(sub_00145AB0_gen);
}

void sub_00145AD0(void)
{
    run_pass(sub_00145AD0_gen);
}

/* CRI's idle thread (its entry, 0x00140200): it counts at CRI_IDLE_COUNT
 * in a loop until CRI_IDLE_STOP is set, then ends its thread. The loop
 * makes no kernel call: on the console it runs at the lowest priority and
 * the scheduler preempts it; under the guest CPU lock it held the lock for
 * good and no other guest thread ran again (the game hung at its third
 * frame once DirectSound worked and CRI started). Same loop, giving the
 * lock up each time round. Nothing reads the count. (JSRF's 0x0013B180;
 * Orta Recomp needed the same.) */
void sub_00140200(void)
{
    while (!MEM32(CRI_IDLE_STOP)) {
        int held;
        MEM32(CRI_IDLE_COUNT) += 1;
        xbox_guest_park_note(0xF0000002u);
        held = guest_cpu_yield_begin();
        SDL_Delay(1);
        guest_cpu_yield_end(held);
    }
    sub_00140200_gen();         /* sees the flag: ends the thread */
}
