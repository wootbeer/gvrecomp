/*
 * Which recompiled program runs. GunValkyrie has one (default.xbe).
 *
 * The generated code and our sources are compiled with
 * src/guest/gunvalkyrie_names.h force-included, so the dispatch is
 * gunvalkyrie_recomp_lookup and friends. The kernel layer and the host's shared
 * code call the unprefixed names; they are defined here.
 */

#include "guest/program.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef void (*recomp_func_t)(void);

extern recomp_func_t gunvalkyrie_recomp_lookup(uint32_t xbox_va);
extern recomp_func_t gunvalkyrie_recomp_lookup_manual(uint32_t xbox_va);
extern int gunvalkyrie_recomp_dispatch_init(void);
extern size_t gunvalkyrie_recomp_dispatch_flat_bytes(void);
extern const char *gunvalkyrie_built_from(void);

static gvr_program active = GVR_PROGRAM_MAIN;

static const char *const names[GVR_PROGRAM_COUNT] = { "gunvalkyrie" };
static const char *const xbes[GVR_PROGRAM_COUNT] = { "default.xbe" };

const char *gvr_program_name(gvr_program p) { return names[p]; }
const char *gvr_program_xbe(gvr_program p) { return xbes[p]; }

bool gvr_program_from_name(const char *name, gvr_program *out)
{
    int i;

    for (i = 0; i < GVR_PROGRAM_COUNT; i++) {
        if (strcmp(name, names[i]) == 0) {
            *out = (gvr_program)i;
            return true;
        }
    }
    return false;
}

const char *gvr_program_built_from(gvr_program p)
{
    return p == GVR_PROGRAM_MAIN ? gunvalkyrie_built_from() : NULL;
}

void gvr_program_select(gvr_program p) { active = p; }
gvr_program gvr_program_active(void) { return active; }

recomp_func_t recomp_lookup(uint32_t xbox_va) { return gunvalkyrie_recomp_lookup(xbox_va); }
recomp_func_t recomp_lookup_manual(uint32_t xbox_va) { return gunvalkyrie_recomp_lookup_manual(xbox_va); }
int recomp_dispatch_init(void) { return gunvalkyrie_recomp_dispatch_init(); }
size_t recomp_dispatch_flat_bytes(void) { return gunvalkyrie_recomp_dispatch_flat_bytes(); }

/* F11 and hangs: the guest threads' waits. Orta's src/hle/wait_trace.c
 * (now src/hle/orta/) hooked XAPI's waits at Orta's addresses; until it is
 * re-addressed for GunValkyrie there is nothing to list. */
void gvr_dump_guest_waits(void) {}
