/*
 * Key and controller bindings for the Xbox buttons (input_map.h). The
 * keyboard's defaults (issue 6): 1-3 the weapons and the grapple, Shift
 * boost (L stick), Alt the R stick's click, Space jump, F fire, Tab the
 * map, Z the timer, E OK, R the special attack (both stick clicks), Q the
 * 180 degree turn, F10 the FPS counter, F11 fullscreen, F5 and F9 save and
 * load a state, F6 and F7 its slot; the mouse's: left
 * fires (R trigger), right boosts (L stick), middle the special attack; the
 * side buttons and the wheel are free to bind.
 */

#include "input_map.h"
#include "gfx/overlay.h"

#include <stdio.h>
#include <string.h>

static const struct {
    const char  *name, *ini;    /* shown; in the settings file */
    gvr_binding  def;
} buttons[GVR_IN_ALL] = {
    [GVR_IN_A]      = { "A",       "a",      { SDL_SCANCODE_E,      SDL_GAMEPAD_BUTTON_SOUTH } },
    [GVR_IN_B]      = { "B",       "b",      { SDL_SCANCODE_3,      SDL_GAMEPAD_BUTTON_EAST } },
    [GVR_IN_X]      = { "X",       "x",      { SDL_SCANCODE_2,      SDL_GAMEPAD_BUTTON_WEST } },
    [GVR_IN_Y]      = { "Y",       "y",      { SDL_SCANCODE_1,      SDL_GAMEPAD_BUTTON_NORTH } },
    [GVR_IN_BLACK]  = { "Black",   "black",  { SDL_SCANCODE_Z,      SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER } },
    [GVR_IN_WHITE]  = { "White",   "white",  { SDL_SCANCODE_TAB,    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER } },
    [GVR_IN_LTRIG]  = { "L trig",  "lt",     { SDL_SCANCODE_SPACE,  GVR_PAD_AXIS + SDL_GAMEPAD_AXIS_LEFT_TRIGGER } },
    [GVR_IN_RTRIG]  = { "R trig",  "rt",     { SDL_SCANCODE_F,      GVR_PAD_AXIS + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_BUTTON_LEFT } },
    [GVR_IN_START]  = { "Start",   "start",  { SDL_SCANCODE_RETURN, SDL_GAMEPAD_BUTTON_START } },
    [GVR_IN_BACK]   = { "Back",    "back",   { SDL_SCANCODE_BACKSPACE, SDL_GAMEPAD_BUTTON_BACK } },
    [GVR_IN_UP]     = { "D-pad up","up",     { SDL_SCANCODE_UP,     SDL_GAMEPAD_BUTTON_DPAD_UP } },
    [GVR_IN_DOWN]   = { "D-pad dn","down",   { SDL_SCANCODE_DOWN,   SDL_GAMEPAD_BUTTON_DPAD_DOWN } },
    [GVR_IN_LEFT]   = { "D-pad lt","left",   { SDL_SCANCODE_LEFT,   SDL_GAMEPAD_BUTTON_DPAD_LEFT } },
    [GVR_IN_RIGHT]  = { "D-pad rt","right",  { SDL_SCANCODE_RIGHT,  SDL_GAMEPAD_BUTTON_DPAD_RIGHT } },
    [GVR_IN_LTHUMB] = { "L stick", "lthumb", { SDL_SCANCODE_LSHIFT, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_BUTTON_RIGHT } },
    [GVR_IN_RTHUMB] = { "R stick", "rthumb", { SDL_SCANCODE_LALT,   SDL_GAMEPAD_BUTTON_RIGHT_STICK } },
    [GVR_IN_SPECIAL] = { "Special", "special", { SDL_SCANCODE_R,     -1, SDL_BUTTON_MIDDLE } },
    [GVR_IN_QTURN]  = { "180 turn","qturn",  { SDL_SCANCODE_Q,      -1 } },
    [GVR_IN_FPS]    = { "FPS",     "fps",    { SDL_SCANCODE_F10,    -1 } },
    [GVR_IN_FULLSCREEN] = { "Fullscrn", "fullscreen", { SDL_SCANCODE_F11, -1 } },
    [GVR_IN_STATE_SAVE] = { "Save st.", "state_save", { SDL_SCANCODE_F5, -1 } },
    [GVR_IN_STATE_LOAD] = { "Load st.", "state_load", { SDL_SCANCODE_F9, -1 } },
    [GVR_IN_STATE_PREV] = { "Slot -",   "state_prev", { SDL_SCANCODE_F6, -1 } },
    [GVR_IN_STATE_NEXT] = { "Slot +",   "state_next", { SDL_SCANCODE_F7, -1 } },
};

static gvr_binding bindings[GVR_IN_ALL];
static SDL_SpinLock mouse_lock;
static float mouse_dx, mouse_dy;
static SDL_AtomicInt mouse_held;

/* Quick taps (input_map.h). "noted" is filled by the event watch, "now" is
 * what the game sees for one frame of its own. */
#define TAP_PADS     8
#define TAP_STALE_MS 100        /* unread for this long (loading): too old to press */
#define TAP_HOLD_MS  33         /* reads with no new frame: a tap still ends */
/* When each was pressed (SDL_GetTicks; 0: not). */
typedef struct taps {
    Uint64 key[SDL_SCANCODE_COUNT];
    Uint64 mouse[SDL_BUTTON_X2 + 1];
    struct { SDL_JoystickID id; Uint64 button[SDL_GAMEPAD_BUTTON_COUNT]; } pad[TAP_PADS];
} taps;
static SDL_SpinLock tap_lock;
static taps tap_noted, tap_now;
static uint64_t tap_frame;
static Uint64 tap_taken;

void gvr_taps_clear(void)
{
    SDL_LockSpinlock(&tap_lock);
    SDL_zero(tap_noted);
    SDL_zero(tap_now);
    SDL_UnlockSpinlock(&tap_lock);
}

bool SDLCALL gvr_taps_event(void *unused, SDL_Event *ev)
{
    Uint64 t = SDL_max(SDL_GetTicks(), 1);

    (void)unused;
    if (ev->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        gvr_taps_clear();
        return true;
    }
    if (ev->type == SDL_EVENT_GAMEPAD_REMOVED) {
        SDL_LockSpinlock(&tap_lock);
        for (int i = 0; i < TAP_PADS; i++) {
            if (tap_noted.pad[i].id == ev->gdevice.which)
                SDL_zero(tap_noted.pad[i]);
            if (tap_now.pad[i].id == ev->gdevice.which)
                SDL_zero(tap_now.pad[i]);
        }
        SDL_UnlockSpinlock(&tap_lock);
        return true;
    }
    if (ev->type != SDL_EVENT_KEY_DOWN && ev->type != SDL_EVENT_MOUSE_BUTTON_DOWN &&
        ev->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN)
        return true;
    if (gvr_overlay_open())             /* the options' press, closing them included */
        return true;
    SDL_LockSpinlock(&tap_lock);
    if (ev->type == SDL_EVENT_KEY_DOWN) {
        /* Alt+Enter is the fullscreen toggle (renderer.c), not a button */
        if (!ev->key.repeat && ev->key.scancode > SDL_SCANCODE_UNKNOWN && ev->key.scancode < SDL_SCANCODE_COUNT &&
            !(ev->key.scancode == SDL_SCANCODE_RETURN && (ev->key.mod & SDL_KMOD_ALT)))
            tap_noted.key[ev->key.scancode] = t;
    } else if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        /* not the click that takes the mouse (gvr_mouse_set_captured) */
        if (SDL_GetAtomicInt(&mouse_held) == 1 && ev->button.button >= 1 && ev->button.button <= SDL_BUTTON_X2)
            tap_noted.mouse[ev->button.button] = t;
    } else if (ev->gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
        int slot = -1;
        for (int i = 0; i < TAP_PADS; i++)
            if (tap_noted.pad[i].id == ev->gbutton.which || (slot < 0 && !tap_noted.pad[i].id))
                slot = i;
        if (slot >= 0) {
            tap_noted.pad[slot].id = ev->gbutton.which;
            tap_noted.pad[slot].button[ev->gbutton.button] = t;
        }
    }
    SDL_UnlockSpinlock(&tap_lock);
    return true;
}

static void drop_stale(Uint64 *at, int n, Uint64 t)
{
    for (int i = 0; i < n; i++)
        if (at[i] && t - at[i] > TAP_STALE_MS)
            at[i] = 0;
}

void gvr_taps_frame(uint64_t frame)
{
    Uint64 t;

    SDL_LockSpinlock(&tap_lock);
    t = SDL_GetTicks();
    if (frame != tap_frame || t - tap_taken > TAP_HOLD_MS) {
        tap_now = tap_noted;
        drop_stale(tap_now.key, SDL_arraysize(tap_now.key), t);
        drop_stale(tap_now.mouse, SDL_arraysize(tap_now.mouse), t);
        for (int i = 0; i < TAP_PADS; i++)
            drop_stale(tap_now.pad[i].button, SDL_arraysize(tap_now.pad[i].button), t);
        SDL_zero(tap_noted);
        tap_frame = frame;
        tap_taken = t;
    }
    SDL_UnlockSpinlock(&tap_lock);
}

bool gvr_key_pressed(SDL_Scancode key)
{
    bool tapped;

    if (key <= SDL_SCANCODE_UNKNOWN || key >= SDL_SCANCODE_COUNT)
        return false;
    SDL_LockSpinlock(&tap_lock);
    tapped = tap_now.key[key] != 0;
    SDL_UnlockSpinlock(&tap_lock);
    return tapped || SDL_GetKeyboardState(NULL)[key];
}

/* The wheel has no held state, only notches. A press lasts 50 ms (3 of the
 * game's frames) and a rest as long follows it, so notches turned quickly
 * are separate presses. The press starts when the game first reads it: a
 * slow frame cannot lose one. No more than 2 notches wait, so the presses
 * stop soon after the wheel does, and a turn the other way drops them; so
 * does a quarter second in which the game read nothing (loading). */
#define WHEEL_MS       50
#define WHEEL_WAITING  2
#define WHEEL_STALE_MS 250      /* 2 notches take 200 */
static float  wheel_part;           /* less than a notch, from fine wheels */
static int    wheel_notches;        /* waiting: up positive */
static int    wheel_down;           /* the button pressed now, 0: none */
static Uint64 wheel_until, wheel_last;

static void wheel_clear(void)
{
    SDL_LockSpinlock(&mouse_lock);
    wheel_part = 0.0f;
    wheel_notches = wheel_down = 0;
    wheel_until = 0;
    SDL_UnlockSpinlock(&mouse_lock);
}

float gvr_mouse_wheel_y(const SDL_MouseWheelEvent *ev)
{
    return ev->direction == SDL_MOUSEWHEEL_FLIPPED ? -ev->y : ev->y;
}

void gvr_mouse_wheel(const SDL_MouseWheelEvent *ev)
{
    float y = gvr_mouse_wheel_y(ev);
    int n;

    if (SDL_GetAtomicInt(&mouse_held) != 1 || y == 0.0f)
        return;
    SDL_LockSpinlock(&mouse_lock);
    if (wheel_part * y < 0.0f)
        wheel_part = 0.0f;
    if ((float)wheel_notches * y < 0.0f)
        wheel_notches = 0;
    wheel_part += SDL_clamp(y, -(float)WHEEL_WAITING, (float)WHEEL_WAITING);
    n = (int)wheel_part;
    wheel_part -= (float)n;
    wheel_notches = SDL_clamp(wheel_notches + n, -WHEEL_WAITING, WHEEL_WAITING);
    wheel_last = SDL_GetTicks();
    SDL_UnlockSpinlock(&mouse_lock);
}

/* The wheel's press at this moment, as a button flag. */
static SDL_MouseButtonFlags wheel_buttons(void)
{
    Uint64 now = SDL_GetTicks();
    SDL_MouseButtonFlags b;

    SDL_LockSpinlock(&mouse_lock);
    if (now >= wheel_until) {
        if (wheel_down) {                       /* let go: rest */
            wheel_down = 0;
            wheel_until = now + WHEEL_MS;
        } else if (wheel_notches) {
            if (now - wheel_last > WHEEL_STALE_MS) {
                wheel_notches = 0;
            } else {
                wheel_down = wheel_notches > 0 ? GVR_WHEEL_UP : GVR_WHEEL_DOWN;
                wheel_notches += wheel_notches > 0 ? -1 : 1;
                wheel_until = now + WHEEL_MS;
            }
        }
    }
    b = wheel_down ? SDL_BUTTON_MASK(wheel_down) : 0;
    SDL_UnlockSpinlock(&mouse_lock);
    return b;
}

void gvr_mouse_set_captured(bool on)
{
    /* 2: just taken -- the buttons count once they have all been let go
     * (the click that took the mouse is not a press in the game). */
    if (!on) {
        SDL_SetAtomicInt(&mouse_held, 0);
        wheel_clear();
    } else
        SDL_CompareAndSwapAtomicInt(&mouse_held, 0, 2);
}

SDL_MouseButtonFlags gvr_mouse_buttons(void)
{
    SDL_MouseButtonFlags b;
    int held = SDL_GetAtomicInt(&mouse_held);

    if (!held)
        return 0;
    b = SDL_GetMouseState(NULL, NULL);
    if (held == 2) {
        if (b)
            return 0;
        SDL_CompareAndSwapAtomicInt(&mouse_held, 2, 1);
    }
    /* a mouse's sixth and seventh buttons are not the wheel */
    b &= SDL_BUTTON_MASK(GVR_WHEEL_UP) - 1;
    SDL_LockSpinlock(&tap_lock);
    for (int i = SDL_BUTTON_LEFT; i <= SDL_BUTTON_X2; i++)
        if (tap_now.mouse[i])
            b |= SDL_BUTTON_MASK(i);
    SDL_UnlockSpinlock(&tap_lock);
    return b | wheel_buttons();
}

static const char *const mouse_names[] = { "-", "left", "middle", "right", "x1", "x2", "whl up", "whl dn" };

const char *gvr_input_pad_label(int pad)
{
    static const struct { int pad; const char *label; } labels[] = {
        { SDL_GAMEPAD_BUTTON_SOUTH, "A (south)" }, { SDL_GAMEPAD_BUTTON_EAST, "B (east)" },
        { SDL_GAMEPAD_BUTTON_WEST, "X (west)" }, { SDL_GAMEPAD_BUTTON_NORTH, "Y (north)" },
        { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "LB" }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "RB" },
        { SDL_GAMEPAD_BUTTON_LEFT_STICK, "LS click" }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, "RS click" },
        { SDL_GAMEPAD_BUTTON_DPAD_UP, "D-up" }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, "D-down" },
        { SDL_GAMEPAD_BUTTON_DPAD_LEFT, "D-left" }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "D-right" },
        { SDL_GAMEPAD_BUTTON_START, "Start" }, { SDL_GAMEPAD_BUTTON_BACK, "Back" },
        { SDL_GAMEPAD_BUTTON_GUIDE, "Guide" },
        { GVR_PAD_AXIS + SDL_GAMEPAD_AXIS_LEFT_TRIGGER, "LT" }, { GVR_PAD_AXIS + SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "RT" },
    };
    for (size_t i = 0; i < SDL_arraysize(labels); i++)
        if (labels[i].pad == pad)
            return labels[i].label;
    return gvr_input_pad_name(pad);
}

const char *gvr_input_mouse_name(int mouse)
{
    return mouse >= 1 && mouse <= GVR_WHEEL_DOWN ? mouse_names[mouse] : "-";
}

void gvr_mouse_add(float dx, float dy)
{
    SDL_LockSpinlock(&mouse_lock);
    mouse_dx += dx;
    mouse_dy += dy;
    SDL_UnlockSpinlock(&mouse_lock);
}

void gvr_mouse_take(float *dx, float *dy)
{
    SDL_LockSpinlock(&mouse_lock);
    *dx = mouse_dx;
    *dy = mouse_dy;
    mouse_dx = mouse_dy = 0.0f;
    SDL_UnlockSpinlock(&mouse_lock);
}
static bool ready;

gvr_binding *gvr_input_bindings(void)
{
    if (!ready)
        gvr_input_reset();
    return bindings;
}

const char *gvr_input_button_name(int b)
{
    return b >= 0 && b < GVR_IN_ALL ? buttons[b].name : "?";
}

bool gvr_input_key_only(int b)
{
    return b >= GVR_IN_FPS && b < GVR_IN_ALL;
}

void gvr_input_swap_clicks(void)
{
    static const int swap[][2] = {
        { SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER },
        { SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER },
    };
    gvr_input_bindings();
    for (int i = 0; i < GVR_IN_ALL; i++)
        for (int j = 0; j < 2; j++) {
            if (bindings[i].pad == swap[j][0])
                bindings[i].pad = swap[j][1];
            else if (bindings[i].pad == swap[j][1])
                bindings[i].pad = swap[j][0];
        }
}

void gvr_input_reset(void)
{
    for (int i = 0; i < GVR_IN_ALL; i++)
        bindings[i] = buttons[i].def;
    ready = true;
}

int gvr_input_pad_level(SDL_Gamepad *g, int pad)
{
    if (!g || pad < 0)
        return 0;
    if (pad >= GVR_PAD_AXIS) {      /* triggers are 0..32767 in SDL */
        int v = SDL_GetGamepadAxis(g, (SDL_GamepadAxis)(pad - GVR_PAD_AXIS));
        return v > 0 ? v * 255 / 32767 : 0;
    }
    if (pad < SDL_GAMEPAD_BUTTON_COUNT) {
        SDL_JoystickID id = SDL_GetGamepadID(g);
        bool tapped = false;
        SDL_LockSpinlock(&tap_lock);
        for (int i = 0; i < TAP_PADS; i++)
            if (tap_now.pad[i].id == id && tap_now.pad[i].button[pad])
                tapped = true;
        SDL_UnlockSpinlock(&tap_lock);
        if (tapped)
            return 255;
    }
    return SDL_GetGamepadButton(g, (SDL_GamepadButton)pad) ? 255 : 0;
}

const char *gvr_input_pad_name(int pad)
{
    const char *s = pad < 0 ? NULL
                  : pad >= GVR_PAD_AXIS ? SDL_GetGamepadStringForAxis((SDL_GamepadAxis)(pad - GVR_PAD_AXIS))
                  : SDL_GetGamepadStringForButton((SDL_GamepadButton)pad);
    return s ? s : "-";
}

bool gvr_input_load_line(const char *name, const char *value)
{
    bool key = strncmp(name, "key_", 4) == 0, pad = strncmp(name, "pad_", 4) == 0;
    bool mouse = strncmp(name, "mouse_", 6) == 0;

    if (mouse) {
        gvr_input_bindings();
        for (int i = 0; i < GVR_IN_ALL; i++)
            if (strcmp(name + 6, buttons[i].ini) == 0) {
                bindings[i].mouse = 0;
                for (int m = 1; m <= GVR_WHEEL_DOWN; m++)
                    if (strcmp(value, mouse_names[m]) == 0)
                        bindings[i].mouse = m;
            }
        return true;
    }
    if (!key && !pad)
        return false;
    gvr_input_bindings();
    for (int i = 0; i < GVR_IN_ALL; i++) {
        if (strcmp(name + 4, buttons[i].ini) != 0)
            continue;
        if (key) {
            bindings[i].key = strcmp(value, "-") == 0 ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(value);
        } else {
            SDL_GamepadButton b = SDL_GetGamepadButtonFromString(value);
            SDL_GamepadAxis a = SDL_GetGamepadAxisFromString(value);
            bindings[i].pad = b != SDL_GAMEPAD_BUTTON_INVALID ? (int)b
                            : a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
                                ? GVR_PAD_AXIS + (int)a : -1;
        }
        return true;
    }
    return true;    /* a key_/pad_ line for no button we know: ignored */
}

size_t gvr_input_save(char *out, size_t cap)
{
    size_t n = 0;

    gvr_input_bindings();
    for (int i = 0; i < GVR_IN_ALL && n < cap; i++) {
        const char *k = bindings[i].key != SDL_SCANCODE_UNKNOWN ? SDL_GetScancodeName(bindings[i].key) : "";
        int w = snprintf(out + n, cap - n, "key_%s=%s\npad_%s=%s\nmouse_%s=%s\n", buttons[i].ini, k[0] ? k : "-",
                         buttons[i].ini, gvr_input_pad_name(bindings[i].pad), buttons[i].ini,
                         gvr_input_mouse_name(bindings[i].mouse));
        if (w < 0)
            break;
        n += (size_t)w;
    }
    return n < cap ? n : cap;
}
