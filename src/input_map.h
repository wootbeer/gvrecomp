#ifndef GVR_INPUT_MAP_H
#define GVR_INPUT_MAP_H

/*
 * Which key and which controller button play each Xbox button, changed in
 * the options overlay (Controls) and saved with the settings. The sticks
 * stay where they are: the left and right sticks, and WASD/IJKL on the
 * keyboard.
 */

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stddef.h>

enum {
    GVR_IN_A, GVR_IN_B, GVR_IN_X, GVR_IN_Y, GVR_IN_BLACK, GVR_IN_WHITE, GVR_IN_LTRIG, GVR_IN_RTRIG,
    GVR_IN_START, GVR_IN_BACK, GVR_IN_UP, GVR_IN_DOWN, GVR_IN_LEFT, GVR_IN_RIGHT, GVR_IN_LTHUMB, GVR_IN_RTHUMB,
    GVR_IN_COUNT,                       /* the Xbox buttons: before this */
    /* Ours (issue 6): two Xbox inputs at once, and two keys of the app. */
    GVR_IN_SPECIAL = GVR_IN_COUNT,      /* both stick clicks: the special attack */
    GVR_IN_QTURN,                       /* R stick click with the right stick back: the 180 degree turn */
    GVR_IN_FPS,                         /* the FPS counter on or off (a key only) */
    GVR_IN_FULLSCREEN,                  /* fullscreen or back, as Alt+Enter (a key only) */
    GVR_IN_STATE_SAVE,                  /* save states (src/hle/savestate.c), keys only: */
    GVR_IN_STATE_LOAD,                  /*   save, load, the slot before, the slot after */
    GVR_IN_STATE_PREV,
    GVR_IN_STATE_NEXT,
    GVR_IN_ALL
};

/* A controller input: a button (SDL_GamepadButton), a trigger
 * (GVR_PAD_AXIS + SDL_GamepadAxis), or none (-1). */
#define GVR_PAD_AXIS 100

/* The mouse wheel, as two more mouse buttons after SDL's five. */
enum { GVR_WHEEL_UP = SDL_BUTTON_X2 + 1, GVR_WHEEL_DOWN };

typedef struct gvr_binding {
    SDL_Scancode key;       /* SDL_SCANCODE_UNKNOWN: none */
    int          pad;
    int          mouse;     /* SDL_BUTTON_LEFT..X2, GVR_WHEEL_UP/DOWN, 0: none */
} gvr_binding;

gvr_binding *gvr_input_bindings(void);          /* GVR_IN_ALL of them */
bool gvr_input_key_only(int b);                 /* FPS, Fullscreen: no controller or mouse */
/* The controller's stick clicks swapped with its bumpers (the L stick's
 * with RB, the R stick's with LB) in every binding; again swaps back. */
void gvr_input_swap_clicks(void);
const char *gvr_input_button_name(int b);       /* "A", "Start", ... */
void gvr_input_reset(void);                     /* the defaults */
/* How far a binding's controller input is pressed, 0..255 (triggers are
 * analog, buttons 0 or 255); 0 without a controller. */
int gvr_input_pad_level(SDL_Gamepad *g, int pad);
const char *gvr_input_pad_name(int pad);        /* "a", "lefttrigger", "-" */
const char *gvr_input_mouse_name(int mouse);    /* "left", ... "-" */
const char *gvr_input_pad_label(int pad);       /* short, for the menu: "A", "RB", "LT" */

/* Mouse motion while the game has the mouse (renderer.c adds it, in window
 * pixels; input_hle.c takes it once a game frame). */
void gvr_mouse_add(float dx, float dy);
void gvr_mouse_take(float *dx, float *dy);
/* Whether the game has the mouse (held in the window): mouse buttons play
 * the game only then, so the click that takes the mouse back does not. */
void gvr_mouse_set_captured(bool on);
SDL_MouseButtonFlags gvr_mouse_buttons(void);    /* none while not captured; the wheel's too */
/* The wheel turned (renderer.c, from its events; up is positive): each
 * notch is one short press of GVR_WHEEL_UP or GVR_WHEEL_DOWN. */
void gvr_mouse_wheel(const SDL_MouseWheelEvent *ev);
float gvr_mouse_wheel_y(const SDL_MouseWheelEvent *ev);     /* up positive, natural scrolling undone */

/* Settings file lines (config.c): key_<button>=<key name>,
 * pad_<button>=<controller input name>. */
bool gvr_input_load_line(const char *name, const char *value);
size_t gvr_input_save(char *out, size_t cap);

/* Quick taps. The game looks at what is held once a frame, so a press let
 * go again before that look was lost. Each press is noted and counts for
 * one of the game's frames, held or not.
 * gvr_taps_event: SDL's event watch, called as SDL's own held state changes
 *   (from whichever thread pumped), not when the event is handled: later,
 *   a press already read as held could count again.
 * gvr_taps_frame: before each read, with the game's frame number; reads in
 *   one frame see the same taps.
 * gvr_taps_clear: the options opened, or the window lost the focus. */
bool SDLCALL gvr_taps_event(void *unused, SDL_Event *ev);
void gvr_taps_frame(uint64_t frame);
void gvr_taps_clear(void);
bool gvr_key_pressed(SDL_Scancode key);         /* held or tapped (never SDL_SCANCODE_UNKNOWN) */

#endif
