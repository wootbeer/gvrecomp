/*
 * Cheats (F1 > Gameplay > Cheats), for testing; off by default.
 *
 * God mode: the player's health is the whole number at +0xA44 of the
 * player's character (the pointer at 0x002393D8), 500 at a mission's start
 * in mission 2, down by each hit (10, 60 ...); the HUD's red bar follows
 * it. Each frame the player moves (modern_sticks.c's physics hook) it is
 * put back to the most it has been for this character, so hits take
 * nothing and a raised maximum (an upgrade) counts.
 */

#include "recomp_types.h"
#include "config.h"

#define CH_HEALTH 0xA44u

void gvr_cheats_player_frame(uint32_t ch)
{
    static uint32_t last_ch;
    static int32_t most;

    if (ch != last_ch) {
        last_ch = ch;
        most = 0;
    }
    int32_t hp = (int32_t)MEM32(ch + CH_HEALTH);
    if (hp > most)
        most = hp;
    if (gvr_settings_get()->god_mode && hp < most)
        MEM32(ch + CH_HEALTH) = (uint32_t)most;
}
