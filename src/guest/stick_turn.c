/*
 * Right stick: Turn (F1 > Gameplay, off by default). GunValkyrie turns the
 * player with the left stick's x and gives the right stick's x a limited
 * twist of the upper body (about 40 degrees each way, springing back on
 * release), so looking round means the left stick. With this on, the
 * right stick's x turns the player as the left stick's does, without a
 * limit, as in newer games; its y still aims up and down.
 *
 * The game reads the pad as six floats in -1..1 (left x, left y, right x,
 * right y and two more), made from the pad's whole numbers by 0x00013AA0
 * (eax: the six numbers, ecx: the floats; no arguments on the stack). The
 * player's turn adds the left x times a rate to its heading each frame
 * (0x0005B630 and the other movement states), with the game's own dead
 * zone and rate; so the right x is added to the left x here, and the right
 * x is then 0 for the twist. Menus read the left x as well: the right
 * stick moves through them as the left does.
 */

#include "recomp_types.h"
#include "config.h"

#define AXIS_LX   0u
#define AXIS_RX   8u

/* The pad's sticks and triggers as floats (thiscall-like: ecx the floats) */
extern void sub_00013AA0_gen(void);
void sub_00013AA0(void)
{
    uint32_t out = g_ecx;

    sub_00013AA0_gen();
    if (!gvr_settings_get()->right_stick_turn)
        return;
    float x = MEMF(out + AXIS_LX) + MEMF(out + AXIS_RX);
    MEMF(out + AXIS_LX) = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x;
    MEMF(out + AXIS_RX) = 0.0f;
}
