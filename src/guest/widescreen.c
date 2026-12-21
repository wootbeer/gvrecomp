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

static bool event_now, zoomed;     /* a cutscene: seen this frame; drawn zoomed (below) */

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

void gvr_gfx_set_zoom43(bool zoom);

void gvr_widescreen_frame(void)
{
    static int logged;
    if (logged < 20 && SDL_getenv("GVR_VIEW_LOG")) {
        logged++;
        SDL_Log("widescreen: %d projection setups this frame", views_this_frame);
    }
    gvr_gfx_set_race(views_this_frame > 0);
    views_this_frame = 0;
    gvr_gfx_set_zoom43(zoomed);         /* how this frame was drawn */
    {
        bool want = event_now && gvr_widescreen_active() && gvr_settings_get()->cutscene_zoom;
        static int logged;
        if (want != zoomed && logged++ < 20)
            SDL_Log("widescreen: %s", want ? "a cutscene, drawn 4:3 and zoomed" : "widened again");
        zoomed = want;
    }
    event_now = false;
}

/* The x scale for the view: (4/3) / aspect for the whole picture, 1 for a
 * window in a sub-rectangle: away from the corner and smaller than the
 * screen. The view moved but full size (a shake: the male character's
 * cannon) is still the whole picture; by the offset alone it was taken for
 * a window and shown 4:3 stretched wide while the shot flew. */
static float view_squeeze(void)
{
    int32_t x = (int32_t)MEM32(VIEWPORT), y = (int32_t)MEM32(VIEWPORT + 4);
    int32_t w = (int32_t)MEM32(VIEWPORT + 8), h = (int32_t)MEM32(VIEWPORT + 12);
    bool moved = x > 8 || x < -8 || y > 8 || y < -8;
    /* A view for a small render target (Valley 1's pool reflection: the
     * cliffs into a 64x64 target, viewport 0,0 64x64) is a texture the
     * game maps onto the water in its own 4:3 terms: squeezed, the
     * reflection came out narrower than at 4:3. */
    bool texture = w > 0 && h > 0 && w < 320 && h < 240;
    bool window = (moved && (w < 600 || h < 440)) || texture;
    static int was = 0;                 /* 0 in place, 1 moved, 2 a window */
    int now = window ? 2 : moved ? 1 : 0;

    if (now != was) {
        static int logged;
        static const char *what[] = { "in place", "moved, still widened (a shake)", "a window, kept 4:3" };
        was = now;
        if (logged++ < 20)
            SDL_Log("widescreen: the view is %s (viewport %d,%d %dx%d)", what[now], x, y, w, h);
    }
    return window || zoomed ? 1.0f : (4.0f / 3.0f) / gvr_widescreen_ratio();
}

/* CMGameGL's projection setter (thiscall, ecx = this): m00 for the aspect
 * shown, then the game's own computation. */
static float applied_squeeze = 1.0f;    /* in the projection the setter made last */

/* Save states (src/hle/savestate.c): it goes with the projection in memory. */
float gvr_widescreen_squeeze_get(void) { return applied_squeeze; }
void gvr_widescreen_squeeze_set(float k) { applied_squeeze = k; }

extern void sub_00154740_gen(void);
void sub_00154740(void)
{
    applied_squeeze = view_squeeze();
    MEMF(PROJ_M00) = applied_squeeze;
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

/* CMGameGL's GetTransform (virtual, stdcall: object, state, out matrix,
 * transposed; state 1 is the projection, read from the setter's copy at
 * 0x00271298). The Rocket Dash (0x000636D0, returning to 0x000636E7)
 * sizes its picture's area of a render target as 512 wide by 512 * x
 * scale / y scale high (384 at 4:3); given the squeezed x scale it drew
 * into 512x288 and stretched that over the screen, the view changing
 * shape for the dash in widescreen only. That caller alone gets the game's
 * own projection, without the squeeze. Everyone else keeps the squeezed
 * one: the vertex programs' constants are loaded from it (0x0014E930), and
 * given it unsqueezed, objects drawn by vertex programs (the pillars'
 * bases in stage 3) stood at their 4:3 places, off the rest. */
#define DASH_SIZING_RETURN 0x000636E7u
extern void sub_00154B20_gen(void);
void sub_00154B20(void)
{
    uint32_t state = MEM32(g_esp + 8), out = MEM32(g_esp + 12), transposed = MEM32(g_esp + 16);
    bool dash = MEM32(g_esp) == DASH_SIZING_RETURN;
    float k = applied_squeeze;

    sub_00154B20_gen();     /* a fourth argument set: transposed (0x00154AD0) */
    if (dash && state == 1 && out && k != 1.0f && k != 0.0f)
        for (int i = 0; i < 4; i++)
            MEMF(out + (transposed ? 4 * i : 16 * i)) /= k;     /* the x column */
}
/* Cutscene zoom (Display, Cutscenes: Zoom; widescreen only). GunValkyrie's
 * story scenes are events: 0x00057870 loads one from the table at
 * 0x00202D30 (directory and .evb pairs: 0-3 the power-ups, 4 "Opening\\"
 * op.evb, 5-6 the last boss, 7-8 the ending, 9 its credits roll), and
 * 0x00057930 (thiscall, ecx = the event's task) runs every frame while one
 * plays, its state at ecx-16 (3 once loaded) and its index at ecx-28.
 * The opening is framed for 4:3 with black bars above and below: widened,
 * the picture between them is a thin strip across a 16:9 screen. Zoomed,
 * the frame is drawn as on a 4:3 screen and shown as wide as the window,
 * the bars cut off above and below (renderer.c). Only events 4-8, the
 * story: the power-ups and the credits were not seen, and a picture that
 * fills the 4:3 screen would lose its top and bottom. The game's draws
 * see the zoom from the frame after the event's first; the renderer shows
 * each frame as it was drawn. */
bool gvr_widescreen_drawn(void)
{
    return gvr_widescreen_active() && !zoomed;
}

void sub_00057930_enter(void)
{
    int32_t index = (int32_t)MEM32(g_ecx - 28);
    if (MEM32(g_ecx - 16) == 3 && index >= 4 && index <= 8)
        event_now = true;
}
