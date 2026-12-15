/*
 * Skip logos (F1 > Gameplay): On (the default), a press of A, Start or a
 * left click during the boot logos skips the rest of them, straight to the
 * title, as in Orta Recomp and Concept of Love; Auto skips them without a
 * press. GunValkyrie's own logos take no press.
 *
 * The logos are three scenes, one after the other: Sega (update 0x00045930),
 * Smilebit (0x00045960) and CRI's ADX (0x000459D0), on one base (update
 * 0x00045720). Each counts its frames at this+0x14 and ends once the count
 * passes 240 (0xF0): fading in over the first 60, out from 180. The last
 * one then waits for the game's loader before it starts the title. Once
 * the press is seen, each logo's count is put past its end as its update
 * starts, so each ends on its first frame; a logo whose picture is still
 * loading, and the ADX logo while the loader is busy, wait as they would.
 *
 * Only the logos at boot are skipped. Left at the title, the game shows
 * them again before its attract demo, and cutting those short leaves it
 * on a black screen for good (issue 10); they play in full. A Sega logo
 * after the ADX one marks that second pass.
 */

#include "recomp_types.h"
#include "config.h"

bool gvr_input_skip_press(void);

#define LOGO_FRAMES   0x14u     /* this+0x14: frames the logo has shown */
#define LOGO_END      0xF1u     /* past 0xF0: the logo ends */

static bool skipping;
static bool adx_seen, boot_done;   /* the boot logos are over */

static void logo_frame(void)
{
    int mode = gvr_settings_get()->skip_logos;

    if (mode == GVR_SKIP_OFF || boot_done)
        return;
    if (!skipping && (mode == GVR_SKIP_AUTO || gvr_input_skip_press()))
        skipping = true;
    if (skipping && MEM32(g_ecx + LOGO_FRAMES) < LOGO_END)
        MEM32(g_ecx + LOGO_FRAMES) = LOGO_END;
}

/* The Sega logo's update (thiscall, ecx = the scene) */
void sub_00045930_enter(void)
{
    if (adx_seen && !boot_done) {
        boot_done = true;
        skipping = false;
    }
    logo_frame();
}

/* The Smilebit logo's update */
void sub_00045960_enter(void)
{
    logo_frame();
}

/* CRI's ADX logo's update, the last */
void sub_000459D0_enter(void)
{
    adx_seen = true;
    logo_frame();
}
