/*
 * Start mission (F1 > Gameplay > Cheats, Off by default): New Game starts at the
 * mission chosen, for testing a later one without playing up to it.
 *
 * The game's state (0x00200B28, its pointer at 0x00233D90) holds the
 * mission at +0 (1..25; the stage files are st%02d_*, 0x0004C390) and a
 * copy at +8. The title's choice is at +0x18; the next scene for it comes
 * from 0x00064280, where New Game (choice 0) sets the mission to 16, the
 * first, before its briefing (scene 14). Set there to another number, the
 * briefing and the stage that follow are that mission's.
 */

#include "recomp_types.h"
#include "config.h"

#include <SDL3/SDL.h>

#define GAME_STATE   0x00233D90u    /* pointer to the game's state */
#define GS_MISSION   0x00u
#define GS_MISSION2  0x08u
#define GS_CHOICE    0x18u          /* the title's choice: 0 New Game */

/* The scene after the title, for its choice (no stack arguments) */
extern void sub_00064280_gen(void);
void sub_00064280(void)
{
    uint32_t g = MEM32(GAME_STATE), choice = g ? MEM32(g + GS_CHOICE) : 0xFFFFFFFFu;
    int m = gvr_settings_get()->start_mission;

    sub_00064280_gen();
    if (choice == 0 && m >= 1 && m <= 25) {
        MEM32(g + GS_MISSION) = (uint32_t)m;
        MEM32(g + GS_MISSION2) = (uint32_t)m;
        SDL_Log("start mission: a new game at mission %d", m);
    }
}
