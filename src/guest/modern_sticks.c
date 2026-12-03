/*
 * Left stick / Right stick: Modern (F1 > Controls, experimental, off by
 * default). Right alone: the right stick's x turns (it takes the left
 * x's place, the game's turn, while pushed), the left stick as in the
 * original. Left: as below
 * (it needs the right stick to turn, so it brings Right with it).
 * GunValkyrie has tank controls: the left stick's y walks forward or
 * back along the player's heading, its x turns, and the right stick's x only twists the upper
 * body about 40 degrees each way, springing back. With Modern the left
 * stick moves the player the way it points, strafing, and the right
 * stick's x turns, without a limit, as in newer games; the right stick's
 * y still aims up and down.
 *
 * The game reads the pad as six floats in -1..1 (left x, left y with up
 * negative, right x, two more, right y with up negative), made from the
 * pad's whole numbers by 0x00013AA0. There the left stick becomes
 * straight forward (or straight back, for the rear half) as far as it is
 * pushed, and the right x becomes the left x, the turn. The movement states then set the
 * player's velocity (+0x10 of its motion object, a vector a frame) along
 * the heading at the game's own speed, acceleration and momentum. The
 * physics step (0x000212F0: the move, walls and floors) gets that velocity
 * turned by the stick's angle from forward (or back), and turned back once
 * it has moved, so the game's own movement keeps its velocity along the
 * heading as it expects; a wall's slide comes back turned with it. When
 * the stick is let go, the last angle stays, so the player's momentum
 * keeps its direction.
 *
 * Only while the player's physics runs (in play, not in the menus or the
 * pause screen) are the sticks changed; the menus read them as they are.
 *
 * Invert Y (F1 > Controls, either sticks setting) swaps the right stick's
 * up and down, where the game reads it, below; in play only, as the rest.
 */

#include "recomp_types.h"
#include "config.h"

#include <math.h>

#define PAD_FLOATS   0x00233F10u    /* port 1's six floats (0x00233EC0+0x50) */
#define AXIS_LX      0u
#define AXIS_LY      4u
#define AXIS_RX      8u
#define AXIS_RY      20u
#define PLAYER_MOTION 0x00263358u   /* the player's motion object (its character's +8) */
#define MO_VELOCITY  0x10u          /* x, y, z a frame */
#define MO_FORWARD   0x20u          /* the heading: (sin, 0, cos) */
#define STICK_DEAD   0.25f          /* below this the left stick is let go */
#define PI_F         3.14159265f

void gvr_cheats_player_frame(uint32_t ch);

static int   in_play;               /* pad reads left while the player's physics still counts */

/* In play: the player moves (not a menu, the pause screen or a cutscene).
 * input_hle.c holds the mouse's aim only then. */
bool gvr_in_play(void)
{
    return in_play > 0;
}
static float move_angle;            /* radians from forward (or back), + to the right */

/* The pad's sticks and triggers as floats (ecx: the six floats; eax: the
 * whole numbers; no arguments on the stack) */
extern void sub_00013AA0_gen(void);
void sub_00013AA0(void)
{
    uint32_t out = g_ecx;

    sub_00013AA0_gen();
    if (out != PAD_FLOATS || in_play <= 0)
        return;                     /* menus and pauses: the sticks as they are */
    in_play--;
    /* Invert Y (F1 > Controls): GunValkyrie has no such option. The mouse
     * moves the right stick (input_hle.c), so it is inverted with it. */
    if (gvr_settings_get()->invert_aim)
        MEMF(out + AXIS_RY) = -MEMF(out + AXIS_RY);
    const gvr_settings *st = gvr_settings_get();
    if (!st->modern_left) {
        if (st->modern_right) {
            /* The right x turns in place of the left x while it is
             * pushed: added together, opposite pushes cancelled and the
             * player stood still. Let go, the left x is the game's turn
             * (and side flips) as in the original. */
            float rx = MEMF(out + AXIS_RX);
            if (fabsf(rx) >= STICK_DEAD)
                MEMF(out + AXIS_LX) = rx;
            MEMF(out + AXIS_RX) = 0.0f;
        }
        return;
    }

    float lx = MEMF(out + AXIS_LX), fwd = -MEMF(out + AXIS_LY), rx = MEMF(out + AXIS_RX);
    float mag = sqrtf(lx * lx + fwd * fwd);
    float ly = 0.0f;

    if (mag >= STICK_DEAD) {
        float a = atan2f(lx, fwd);
        if (mag > 1.0f)
            mag = 1.0f;
        if (fwd < -0.1f) {          /* the rear half: the game's backward walk, turned */
            ly = mag;
            a = a > 0 ? a - PI_F : a + PI_F;
        } else
            ly = -mag;
        move_angle = a;
    }
    MEMF(out + AXIS_LX) = rx;
    MEMF(out + AXIS_LY) = ly;
    MEMF(out + AXIS_RX) = 0.0f;
}

/* Turn a velocity's horizontal part by a (radians, + to the right) about
 * the heading */
static void turn_velocity(uint32_t mo, float a)
{
    float fx = MEMF(mo + MO_FORWARD), fz = MEMF(mo + MO_FORWARD + 8);
    float rx = fz, rz = -fx;                    /* the player's right */
    float vx = MEMF(mo + MO_VELOCITY), vz = MEMF(mo + MO_VELOCITY + 8);
    float vf = vx * fx + vz * fz, vr = vx * rx + vz * rz;
    float c = cosf(a), s = sinf(a);
    float nf = vf * c - vr * s, nr = vf * s + vr * c;

    MEMF(mo + MO_VELOCITY) = fx * nf + rx * nr;
    MEMF(mo + MO_VELOCITY + 8) = fz * nf + rz * nr;
}

/* A character's physics step (thiscall, ecx the character, +8 its motion
 * object) */
extern void sub_000212F0_gen(void);
void sub_000212F0(void)
{
    uint32_t ch = g_ecx, mo = MEM32(ch + 8);
    float a = move_angle;

    /* The player only, by its motion object: 0x00263358, filled by the
     * game manager's "player 0" (0x000CA370). Not 0x00237A44, the motion
     * object last worked on (a shot's while one is fired), nor 0x002393D8,
     * a field of the frame's update list that holds the player only while
     * nothing is listed before it: after a few minutes it held something
     * else, and Invert Y, Modern sticks and God mode stopped (issue 5). */
    if (mo == 0 || mo != MEM32(PLAYER_MOTION)) {
        sub_000212F0_gen();
        return;
    }
    in_play = 3;
    gvr_cheats_player_frame(ch);        /* cheats.c */
    if (!gvr_settings_get()->modern_left) {
        sub_000212F0_gen();
        return;
    }
    turn_velocity(mo, a);
    sub_000212F0_gen();
    turn_velocity(mo, -a);
}
