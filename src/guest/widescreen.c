/*
 * Widescreen for GunValkyrie: not found yet, so every picture is 4:3.
 *
 * Mad Dash Recomp widened its one camera constructor's aspect
 * (src/reference/maddash/widescreen.c); GunValkyrie's camera is still to
 * be found. Until then these answer for the renderer and the menu.
 */

#include "config.h"

bool gvr_widescreen_active(void)
{
    return false;
}

float gvr_widescreen_ratio(void)
{
    return 4.0f / 3.0f;
}

bool gvr_widescreen_needs_restart(void)
{
    return false;
}

void gvr_widescreen_frame(void) {}
