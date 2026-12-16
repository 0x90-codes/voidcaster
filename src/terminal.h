/*
 * VOIDCASTER - terminal frontend.
 *
 * Uses 24-bit ANSI colours when available and Unicode upper-half blocks.
 * Modern terminals that implement the kitty keyboard protocol get true
 * key-release events; legacy terminals use a short auto-release fallback.
 */
#ifndef VOIDCASTER_TERMINAL_H
#define VOIDCASTER_TERMINAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <termios.h>

#include "render.h"

typedef enum {
    COLOR_AUTO = 0,
    COLOR_TRUECOLOR,
    COLOR_256
} ColorMode;

typedef enum {
    VCKEY_FORWARD = 0,
    VCKEY_BACK,
    VCKEY_STRAFE_LEFT,
    VCKEY_STRAFE_RIGHT,
    VCKEY_TURN_LEFT,
    VCKEY_TURN_RIGHT,
    VCKEY_SPRINT,
    VCKEY_INTERACT,
    VCKEY_MAP,
    VCKEY_HELP,
    VCKEY_PAUSE,
    VCKEY_RESTART,
    VCKEY_QUIT,
    VCKEY_COUNT
} KeyId;

typedef struct {
    bool held[VCKEY_COUNT];
    bool pressed[VCKEY_COUNT];
    bool any_pressed;
} InputState;

typedef struct {
    char title[32];
    char status[192];
    char hint[96];
    bool alert;
} Hud;

typedef struct {
    int in_fd;
    int out_fd;
    int cols;
    int rows;
    bool truecolor;
    bool kitty_keys;
    bool active;
    bool alt_screen;

    struct termios saved_termios;

    bool key_down[VCKEY_COUNT];
    double last_seen[VCKEY_COUNT];
    double last_action[VCKEY_COUNT];

    uint8_t inbuf[4096];
    size_t in_len;
    double pending_escape_at;

    char *out;
    size_t out_cap;
    size_t out_len;
} Terminal;

bool terminal_init(Terminal *term, ColorMode color_mode);
void terminal_shutdown(Terminal *term);

bool terminal_refresh_size(Terminal *term);
void terminal_present(Terminal *term, const Canvas *canvas, const Hud *hud);

void terminal_poll(Terminal *term, InputState *input, double timeout_seconds);
void terminal_show_help(Terminal *term);
bool terminal_show_ending(Terminal *term, int shards, int doors_opened,
                          double seconds);
void terminal_clear_screen(Terminal *term);

void terminal_install_signals(void);
bool terminal_quit_requested(void);
bool terminal_take_resize(void);

#endif /* VOIDCASTER_TERMINAL_H */
