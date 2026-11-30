/*
 * Widescreen (Aspect 16:9 or 21:9 in F1 or gvrecomp.ini): ours, since
 * GunValkyrie has no 16:9 mode of its own.
 *
 * As in Concept of Love (JSRF): GunValkyrie draws through the same Smilebit
 * renderer layer, CMGameGL, and its projection setter and frustum setup are
 * JSRF's instruction for instruction (tools/xbe_match.py), at other
 * addresses.
 *
 * The 3D view: the projection setter (0x00154740) builds every perspective
 * from a matrix in the game's data at 0x0022ACD0. It computes the y scale
 * from the screen size and leaves the x scale, m00, at its constant 1.0.
 * Making m00 (4/3) / aspect keeps the vertical view and shows more across:
 * the picture is drawn anamorphic into the same 640x480 and the window pass
 * shows it at the wider shape (renderer.c, gvr_widescreen_ratio). The
 * setter copies the matrix to 0x00271298 for the vertex programs, so both
 * paths see it.
 *
 * Culling: the frustum setup (0x00154310) keeps the view's side planes as
 * 1/cos and tan of the half-angles, the horizontal pair at 0x00271220..2C
 * from the camera's tan(fov/2) at this+0x54. Things outside them are not
 * drawn, so with the wider view they would pop in at the sides; the
 * horizontal pair is widened to match.
 *
 * A 3D window in a sub-rectangle of the screen keeps the game's own
 * projection (CMGameGL's viewport, 0x00271270, away from the corner).
 * Screen-space draws (the HUD, menus, text) are narrowed back to their 4:3
 * shape by d3d_hle.c (hud_squeeze).
 */

#include "recomp_types.h"
#include "config.h"

#include <SDL3/SDL.h>
#include <math.h>

#define PROJ_M00  0x0022ACD0u   /* the projection's x scale */
#define FRUSTUM_H 0x00271220u   /* 1/cos h, -tan h, 1/cos h, tan h */
#define VIEWPORT  0x00271270u   /* CMGameGL's D3DVIEWPORT8: x, y, width, height */

float gvr_widescreen_ratio(void)
{
    switch (gvr_settings_get()->aspect) {
    case GVR_ASPECT_16_9: return 16.0f / 9.0f;
    case GVR_ASPECT_21_9: return 64.0f / 27.0f;
    default:              return 4.0f / 3.0f;
    }
}

bool gvr_widescreen_active(void)
{
    return gvr_settings_get()->aspect != GVR_ASPECT_4_3;
}

/* The setting takes effect at the game's next projection, every frame. */
bool gvr_widescreen_needs_restart(void)
{
    return false;
}

/* Frame interpolation blends a frame only when the game set its 3D view up
 * in it (the projection setter ran): gameplay, the title's and intro's 3D.
 * Called at Swap for the frame being handed over. */
void gvr_gfx_set_race(bool race);
static int views_this_frame;

void gvr_widescreen_frame(void)
{
    static int logged;
    if (logged < 20 && SDL_getenv("GVR_VIEW_LOG")) {
        logged++;
        SDL_Log("widescreen: %d projection setups this frame", views_this_frame);
    }
    gvr_gfx_set_race(views_this_frame > 0);
    views_this_frame = 0;
}

/* The x scale for the view: (4/3) / aspect for the whole picture, 1 for a
 * window in a sub-rectangle (a few pixels off the corner, a shake, is
 * still the whole picture). */
static float view_squeeze(void)
{
    int32_t x = (int32_t)MEM32(VIEWPORT), y = (int32_t)MEM32(VIEWPORT + 4);
    bool window = x > 8 || x < -8 || y > 8 || y < -8;

    return window ? 1.0f : (4.0f / 3.0f) / gvr_widescreen_ratio();
}

/* CMGameGL's projection setter (thiscall, ecx = this): m00 for the aspect
 * shown, then the game's own computation. */
extern void sub_00154740_gen(void);
void sub_00154740(void)
{
    MEMF(PROJ_M00) = view_squeeze();
    views_this_frame++;
    {   /* GVR_VIEW_LOG: which camera objects set their view up, and how */
        static int n;
        const char *at = SDL_getenv("GVR_VIEW_LOG");
        uint64_t gvr_gfx_frame_count(void);
        if (n < 60 && at && gvr_gfx_frame_count() >= (uint64_t)SDL_strtoull(at, NULL, 10)) {
            uint32_t self = g_ecx;
            n++;
            SDL_Log("widescreen: setup this=%08x from %08x fov-tan %g +58 %g +5c %g +60 %g vp %d,%d %dx%d", self,
                    MEM32(g_esp), MEMF(self + 0x54), MEMF(self + 0x58), MEMF(self + 0x5C), MEMF(self + 0x60),
                    (int32_t)MEM32(VIEWPORT), (int32_t)MEM32(VIEWPORT + 4), (int32_t)MEM32(VIEWPORT + 8),
                    (int32_t)MEM32(VIEWPORT + 12));
        }
    }
    sub_00154740_gen();
}

/* CMGameGL's frustum setup (thiscall, ecx = this): the game's planes, then
 * the horizontal ones for the view shown. */
extern void sub_00154310_gen(void);
void sub_00154310(void)
{
    uint32_t self = g_ecx;
    float k = view_squeeze();

    sub_00154310_gen();
    if (k != 1.0f) {
        float t = MEMF(self + 0x54) / k, c = sqrtf(1.0f + t * t);
        MEMF(FRUSTUM_H + 0x0) = c;
        MEMF(FRUSTUM_H + 0x4) = -t;
        MEMF(FRUSTUM_H + 0x8) = c;
        MEMF(FRUSTUM_H + 0xC) = t;
    }
}

/* CMGameGL's transform call (stdcall: object, state, matrix; matrix -1:
 * the object's matrix stack top). State 1 is the projection: the Rocket
 * Dash hands its own, zoomed one through here (x scale 0.98, y 2.32 where
 * the camera's is 1 and 1.33), not through the setter above, so its view
 * kept the game's 4:3 x scale and changed shape in widescreen. A
 * perspective projection for the whole picture gets the same x squeeze,
 * on its x column, for the call; the game's matrix is left as it was. */
extern void sub_00154CA0_gen(void);
void sub_00154CA0(void)
{
    uint32_t object = MEM32(g_esp + 4), state = MEM32(g_esp + 8), m = MEM32(g_esp + 12);
    float k = view_squeeze(), saved[4];
    bool squeeze = false;

    if (state == 1 && m == 0xFFFFFFFFu && object)
        m = MEM32(MEM32(object + 0x64));
    if (state == 1 && m && m != 0xFFFFFFFFu && k != 1.0f &&
        MEMF(m + 44) == 1.0f && MEMF(m + 60) == 0.0f) {         /* perspective: w = z */
        squeeze = true;
        for (int r = 0; r < 4; r++) {
            saved[r] = MEMF(m + 16 * r);
            MEMF(m + 16 * r) = saved[r] * k;
        }
    }
    sub_00154CA0_gen();
    if (squeeze)
        for (int r = 0; r < 4; r++)
            MEMF(m + 16 * r) = saved[r];
}
