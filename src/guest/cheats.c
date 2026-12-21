/*
 * Cheats (F1 > Gameplay > Cheats), for testing; off by default.
 *
 * God mode: a character's health is the whole number at +0x194 of its
 * motion object (its +8; for the player, +0xA44 of the character too),
 * 500 at most. A hit (0x0001D740, thiscall on the character) takes the
 * damage waiting at +0x188, less the armour's share, from the health,
 * kept to 0..500, and if that leaves 0 the character dies there and then.
 * For the player, the health is raised by the whole damage before the hit
 * is taken, so it comes out where it was (or higher by the armour's share,
 * up to 500): the hit still lands (its stagger and vibration) but takes
 * nothing and cannot kill. Putting the health
 * back after the hit, as before, came too late for a hit bigger than what
 * was left (issue 10). Not in the attract demo, nor while one is recorded
 * (the game state's +0x28, bits 2 and 1): a demo replays recorded presses,
 * and changing what a hit does would change where it goes.
 */

#include "recomp_types.h"
#include "config.h"

#define PLAYER_MOTION 0x00263358u   /* the player's motion object (as modern_sticks.c) */
#define MO_DAMAGE     0x188u        /* damage waiting to be taken */
#define MO_HEALTH     0x194u
#define GAME_STATE    0x00233D90u   /* pointer to the game's state */
#define GS_DEMO       0x28u         /* bit 1: recording a demo, bit 2: playing one */

static bool in_demo(void)
{
    uint32_t g = MEM32(GAME_STATE);
    return g && (MEM8(g + GS_DEMO) & 3);
}

/* A character's hit (thiscall, ecx the character) */
void sub_0001D740_enter(void)
{
    uint32_t mo = MEM32(g_ecx + 8);

    if (!gvr_settings_get()->god_mode || in_demo() || mo == 0 || mo != MEM32(PLAYER_MOTION))
        return;
    int32_t dmg = (int32_t)MEM32(mo + MO_DAMAGE), hp = (int32_t)MEM32(mo + MO_HEALTH);
    if (dmg > 0 && hp > 0)
        MEM32(mo + MO_HEALTH) = (uint32_t)(hp + dmg);
}
/* The game's progress: GVP, the money spent in the Power Up screen, is the
 * int at +0x27DC (the results screen adds a mission's GVP to it, clamped to
 * 0x7FFFFFFF; one mission's GVP is shown up to 99,999,999). */
#define GAME_PROGRESS 0x00233D30u
#define GP_GVP        0x27DCu
#define GVP_MAX       99999999u

/* Once a frame on the game thread (Direct3DDevice::Swap) */
void gvr_cheats_frame(void)
{
    uint32_t p = MEM32(GAME_PROGRESS);

    if (gvr_settings_get()->max_gvp && p && !in_demo() && MEM32(p + GP_GVP) != GVP_MAX)
        MEM32(p + GP_GVP) = GVP_MAX;
}
