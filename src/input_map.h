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
    GVR_IN_COUNT
};

/* A controller input: a button (SDL_GamepadButton), a trigger
 * (GVR_PAD_AXIS + SDL_GamepadAxis), or none (-1). */
#define GVR_PAD_AXIS 100

typedef struct gvr_binding {
    SDL_Scancode key;       /* SDL_SCANCODE_UNKNOWN: none */
    int          pad;
    int          mouse;     /* SDL_BUTTON_LEFT..X2, 0: none */
} gvr_binding;

gvr_binding *gvr_input_bindings(void);          /* GVR_IN_COUNT of them */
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
SDL_MouseButtonFlags gvr_mouse_buttons(void);    /* none while not captured */

/* Settings file lines (config.c): key_<button>=<key name>,
 * pad_<button>=<controller input name>. */
bool gvr_input_load_line(const char *name, const char *value);
size_t gvr_input_save(char *out, size_t cap);

#endif
