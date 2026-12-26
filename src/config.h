#ifndef GVR_CONFIG_H
#define GVR_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#define GVR_PATH_MAX 1024

/* VSync: On waits for the display (FIFO); Fast shows the newest frame at
 * each refresh without tearing (mailbox); Off shows frames at once (may
 * tear). */
enum { GVR_VSYNC_ON, GVR_VSYNC_FAST, GVR_VSYNC_OFF };

typedef struct gvr_config {
    char game_dir[GVR_PATH_MAX];    /* folder holding default.xbe and media/ */
} gvr_config;

/* Options the overlay menu (F1) changes; saved with the rest. */
enum { GVR_SKIP_OFF, GVR_SKIP_PRESS, GVR_SKIP_AUTO };     /* skip_logos */

typedef struct gvr_settings {
    int  render_scale2;     /* 2-16: render targets at half this multiple of the game's size (3: 1.5x) */
    int  msaa;              /* 1, 2, 4 or 8 samples */
    int  aspect;            /* GVR_ASPECT_*; 16:9 is the game's own widescreen mode */
    bool hud_edges;         /* 21:9: the HUD out to the screen's sides, not its 16:9 layout (d3d_hle.c) */
    int  fit;               /* GVR_FIT_*: how the picture fills the window */
    int  movie_fit;         /* GVR_MOVIE_*: how a movie's picture fills it (renderer.c) */
    bool soft_filter;       /* TV-like vertical softening at presentation */
    bool smooth_2d;         /* the HUD, menus and text filtered smoothly where the game asks for
                               sharp (point) filtering (d3d_hle.c) */
    bool cutscene_zoom;     /* widescreen: cutscenes drawn 4:3 and zoomed to the window's width
                               (src/guest/widescreen.c) */
    int  master_volume;     /* 0-100 % */
    bool show_fps;
    bool show_building;     /* "Building shaders" in the corner while they are made */
    bool gpu_vertex;        /* vertex programs on the GPU (shaders/vsh.vert), not the CPU */
    bool gpu_fixed;         /* fixed-function vertices on the GPU (shaders/fvf.vert) */
    bool frame_interp;      /* frames between the game's 60, blended (renderer.c) */
    int  lsfg_multiplier;   /* Lossless Scaling frame generation: pictures per game
                               frame, 2-4; 1 off (lsfg_present.cpp, from the next start) */
    bool lsfg_performance;  /* its performance mode, lighter and less exact */
    char lsfg_dll[GVR_PATH_MAX];    /* the player's Lossless.dll; "" looks in the usual places */
    bool fullscreen;        /* borderless, the whole monitor (Alt+Enter) */
    bool fxaa;              /* edge smoothing on the finished frame (shaders/screen.frag) */
    int  vsync;             /* GVR_VSYNC_*: how frames reach the screen (renderer.c) */
    bool fps30;             /* Orta's frames shown every other one, a steady 30 fps (renderer.c) */
    bool shadow_original;   /* Shadows: Low, shadow maps at the game's size, not scaled (renderer.c) */
    int  anisotropy;        /* 1 off, 2, 4, 8, 16: anisotropic filtering of smooth-filtered textures */
    int  bloom;             /* 0 off, 1 low, 2 high: on the scene, before the HUD (renderer.c) */
    int  win_x, win_y, win_w, win_h;    /* the window when not fullscreen (w 0: not set yet) */
    bool win_maximized;
    bool mouse_aim;         /* the mouse is the right stick, the aim (input_hle.c) */
    int  mouse_speed;       /* 10-400 % */
    bool god_mode;          /* the player's health kept full (src/guest/cheats.c) */
    bool max_gvp;           /* GVP kept at 99,999,999 (src/guest/cheats.c) */
    int  start_mission;     /* 0 off, else New Game starts at that mission (src/guest/start_mission.c) */
    int  skip_logos;        /* GVR_SKIP_*: the boot logos skipped by a press, or at once (src/guest/intro_skip.c) */
    bool modern_left;       /* the left stick moves and strafes (src/guest/modern_sticks.c) */
    bool modern_right;      /* the right stick's x turns (implied by modern_left) */
    bool invert_aim;        /* the right stick's (and the mouse's) up and down swapped (the same file) */
    bool look_spring;       /* the aim springs back when the right stick is let go (off: held, input_hle.c) */
    bool skip_launcher;     /* start the game without the launcher (src/main.c; Shift held shows it) */
    int  rumble;            /* controller vibration strength, 0-100 % (src/hle/input_hle.c) */
    int  touch_buttons;     /* Android: GVR_TOUCH_*, when the on-screen controls show (src/android/) */
    int  touch_size;        /* Android: their size, 90-130 % (touch_controls.c) */
    int  touch_opacity;     /* Android: their opacity, 10-100 % */
    char gpu_driver[64];    /* Android: a custom Vulkan driver's folder in gpu_drivers/, "" the
                               system's (src/android/android_gpu.c, from the next start) */
    bool depth_reversed;    /* depth stored as 1 - z (renderer.c, read at start) */
    /* Picture (present.frag), on the finished frame: */
    bool picture_crt;       /* a CRT's darker midtones: x^(2.5/2.2) */
    int  pic_brightness;    /* -50..50, % added */
    int  pic_contrast;      /* 50..150 % */
    int  pic_gamma;         /* 50..200: 100 as is, more brightens the midtones */
    int  pic_saturation;    /* 0..200 % */
    int  audio_out;         /* GVR_AUDIO_*: stereo; mono; headphones (with hrtf off, a model head);
                               5.1, 3D sounds around four speakers (mixer.c); or 7.1, six */
    bool hrtf;              /* 3D sounds through the Xbox's HRTF filters (on 5.1 shared front and
                               back), else a pan, the model head or the corners (dsound_hle.c) */
    int  head_size;         /* GVR_HEAD_*: the head the HRTF is fitted to (dsound_hle.c) */
    int  night_mode;        /* 0 off, 1 low, 2 high: quiet up, loud down (mixer.c) */
} gvr_settings;

/* 21:9 is the game's widescreen mode made wider (2.37:1, 64:27). */
enum { GVR_ASPECT_4_3, GVR_ASPECT_16_9, GVR_ASPECT_21_9, GVR_ASPECT_COUNT };
enum { GVR_AUDIO_STEREO, GVR_AUDIO_MONO, GVR_AUDIO_HEADPHONES, GVR_AUDIO_SURROUND, GVR_AUDIO_SURROUND71,
       GVR_AUDIO_COUNT };
#define GVR_AUDIO_IS_SURROUND(o) ((o) == GVR_AUDIO_SURROUND || (o) == GVR_AUDIO_SURROUND71)
enum { GVR_HEAD_SMALLEST, GVR_HEAD_SMALL, GVR_HEAD_NORMAL, GVR_HEAD_LARGE, GVR_HEAD_LARGEST, GVR_HEAD_COUNT };
/* Android's on-screen controls: hidden while a gamepad is connected, always shown, or never. */
enum { GVR_TOUCH_AUTO, GVR_TOUCH_ALWAYS, GVR_TOUCH_OFF, GVR_TOUCH_COUNT };
/* The whole picture with bars; stretched to the window; zoomed to fill it,
 * the overflow cut off. */
enum { GVR_FIT_BARS, GVR_FIT_STRETCH, GVR_FIT_ZOOM, GVR_FIT_COUNT };
/* Movies: as the game frames them (Fit to window, the default); or the
 * picture alone, whole (bars where the window's shape differs), stretched
 * or zoomed. */
enum { GVR_MOVIE_ORIGINAL, GVR_MOVIE_BARS, GVR_MOVIE_STRETCH, GVR_MOVIE_ZOOM, GVR_MOVIE_COUNT };

/* Whether the game set itself up in its widescreen mode (anamorphic 16:9,
 * or wider: a wider view squeezed into 640x480), which it reads once at
 * start, and the shape its picture is meant to be shown at (4/3 when not
 * widescreen): src/guest/widescreen.c. */
bool gvr_widescreen_active(void);
/* Game thread: this frame is drawn wide (widescreen, and not a cutscene
 * zoomed: drawn 4:3 and shown zoomed). */
bool gvr_widescreen_drawn(void);
float gvr_widescreen_ratio(void);
/* The aspect setting asks for 4:3 in a widescreen game or the other way:
 * that takes a restart (16:9 and 21:9 switch at the next frame). */
bool gvr_widescreen_needs_restart(void);
/* Game thread, once a frame: applies a change between 16:9 and 21:9. */
void gvr_widescreen_frame(void);
void gvr_cheats_frame(void);            /* src/guest/cheats.c, at each Swap */
void gvr_savestate_frame(void);         /* src/hle/savestate.c, at each Swap */
#include <SDL3/SDL_scancode.h>
bool gvr_savestate_key(SDL_Scancode sc);  /* main thread: a save state key? */

/* The current settings: defaults until gvr_config_load reads the file. */
gvr_settings *gvr_settings_get(void);
/* Write the settings, keeping the game folder the file already holds. */
bool gvr_settings_save(void);
/* A setting from the command line (--name value): name as in the settings
 * file (dashes for underscores; a few aliases: scale, output, volume...),
 * value as there. For this run only: a save keeps the file's value unless
 * the setting was changed since. False: no such setting. */
bool gvr_settings_set(const gvr_config *cfg, const char *name, const char *value);
/* Whether gvr_settings_set takes name (before the settings are loaded). */
bool gvr_settings_known(const char *name);
/* The settings into the log, when they differ from the last time. */
void gvr_settings_log(void);

/* Where settings, saves and imported game files live. With a portable.txt
 * next to the executable this is the executable's folder; a new player
 * gets one made there (portable by default); a player with data in the
 * per-user folder keeps it. Always ends in a path separator. */
const char *gvr_data_dir(void);
/* Which of those gvr_data_dir chose and why, for the log. */
extern const char *gvr_data_dir_note;
/* --data-dir DIR (or --save-dir) and --log-dir DIR, for this run, before
 * anything asks for the folders: DIR is made if missing. False if it
 * cannot be. */
bool gvr_data_dir_set(const char *dir);
bool gvr_log_dir_set(const char *dir);
/* Where the logs go (gvrecomp.log, xbox_kernel.log): --log-dir, or the
 * data folder. Ends in a path separator. */
const char *gvr_log_dir(void);

/* The log file this run writes, empty without one (main.c); a crash report
 * names it. */
extern char gvr_log_file[GVR_PATH_MAX];

/* The console's E: (TDATA, UDATA), where the game keeps its saves (several:
 * it has its own save-file screen): saves/E in the data folder. Written
 * without a trailing separator. */
void gvr_save_dir(char *out, size_t len);

bool gvr_config_load(gvr_config *cfg);
bool gvr_config_save(const gvr_config *cfg);

#endif
