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
 * still the whole picture). A view drawn into one of the game's own
 * render targets is a whole picture wherever its viewport sits: the Rocket
 * Dash draws the scene into a 512x288 area of a texture and stretches it
 * over the screen, and kept 4:3 it changed shape in widescreen only
 * (Concept of Love's boost, the same kind of pass). */
bool gvr_d3d_drawing_to_texture(void);

static float view_squeeze(void)
{
    int32_t x = (int32_t)MEM32(VIEWPORT), y = (int32_t)MEM32(VIEWPORT + 4);
    bool offset = x > 8 || x < -8 || y > 8 || y < -8;
    bool window = offset && !gvr_d3d_drawing_to_texture();

    if (offset && gvr_widescreen_active()) {        /* which one, a few times */
        static int logged;
        if (logged < 6) {
            logged++;
            SDL_Log("widescreen: a view at %d,%d %dx%d, %s", x, y, (int32_t)MEM32(VIEWPORT + 8),
                    (int32_t)MEM32(VIEWPORT + 12), window ? "a window: kept 4:3" : "into a texture: wide");
        }
    }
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
