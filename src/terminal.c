/*
 * VOIDCASTER - ANSI terminal backend.
 *
 * Each character cell encodes two vertical pixels with U+2580 (upper half
 * block): the upper pixel is the foreground colour and the lower pixel is
 * the background colour.  The renderer is therefore allowed to use square
 * pixels even though terminal cells are usually twice as tall as wide.
 */
#define _DEFAULT_SOURCE

#include "terminal.h"

#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/ioctl.h>

#define ESC_BUF_SIZE (sizeof(((Terminal *)0)->inbuf))

static volatile sig_atomic_t g_quit_signal = 0;
static volatile sig_atomic_t g_resize_signal = 0;

/* ------------------------------------------------------------------ */
/* Signals                                                            */
/* ------------------------------------------------------------------ */

static void signal_handler(int sig)
{
    if (sig == SIGWINCH) {
        g_resize_signal = 1;
    } else {
        g_quit_signal = 1;
    }
}

void terminal_install_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);

    sigaction(SIGWINCH, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGQUIT, &sa, NULL);
}

bool terminal_quit_requested(void)
{
    return g_quit_signal != 0;
}

bool terminal_take_resize(void)
{
    if (g_resize_signal) {
        g_resize_signal = 0;
        return true;
    }
    return false;
}

static double now_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

/* ------------------------------------------------------------------ */
/* Buffered output                                                    */
/* ------------------------------------------------------------------ */

static bool out_reserve(Terminal *term, size_t extra)
{
    if (extra > SIZE_MAX - term->out_len) return false;
    size_t need = term->out_len + extra;
    if (need <= term->out_cap) return true;

    size_t cap = term->out_cap ? term->out_cap : 16384;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    char *p = realloc(term->out, cap);
    if (p == NULL) return false;
    term->out = p;
    term->out_cap = cap;
    return true;
}

static void out_bytes(Terminal *term, const char *data, size_t len)
{
    if (!out_reserve(term, len)) return;
    memcpy(term->out + term->out_len, data, len);
    term->out_len += len;
}

static void out_str(Terminal *term, const char *s)
{
    out_bytes(term, s, strlen(s));
}

static void out_char(Terminal *term, char c)
{
    if (!out_reserve(term, 1)) return;
    term->out[term->out_len++] = c;
}

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void out_fmt(Terminal *term, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof(buf)) n = (int)sizeof(buf) - 1;
    out_bytes(term, buf, (size_t)n);
}

static void out_spaces(Terminal *term, int count)
{
    while (count-- > 0) out_char(term, ' ');
}

static void out_cursor(Terminal *term, int row, int col)
{
    if (row < 1) row = 1;
    if (col < 1) col = 1;
    out_fmt(term, "\x1b[%d;%dH", row, col);
}

static int rgb_to_ansi256(uint32_t c)
{
    static const int cube[6] = { 0, 95, 135, 175, 215, 255 };
    int r = color_r(c);
    int g = color_g(c);
    int b = color_b(c);

    int ri = 0, gi = 0, bi = 0;
    int best = 1 << 30;
    for (int i = 0; i < 6; ++i) {
        int dr = r - cube[i];
        for (int j = 0; j < 6; ++j) {
            int dg = g - cube[j];
            for (int k = 0; k < 6; ++k) {
                int db = b - cube[k];
                int dist = dr * dr + dg * dg + db * db;
                if (dist < best) {
                    best = dist;
                    ri = i;
                    gi = j;
                    bi = k;
                }
            }
        }
    }

    int cube_index = 16 + 36 * ri + 6 * gi + bi;
    int cube_error = best;

    /* Compare against the xterm 24-step grey ramp. */
    int avg = (r + g + b) / 3;
    int gray_slot = (avg - 8 + 5) / 10;
    gray_slot = clampi(gray_slot, 0, 23);
    int gray_value = 8 + gray_slot * 10;
    int dr = r - gray_value;
    int dg = g - gray_value;
    int db = b - gray_value;
    int gray_error = dr * dr + dg * dg + db * db;
    int spread = maxf((float)maxf((float)r, (float)maxf((float)g, (float)b)) -
                      minf((float)r, minf((float)g, (float)b)), 0.0f);

    if (gray_error < cube_error && spread < 32) return 232 + gray_slot;
    return cube_index;
}

static void out_fg(Terminal *term, uint32_t c)
{
    if (term->truecolor) {
        out_fmt(term, "\x1b[38;2;%d;%d;%dm",
                color_r(c), color_g(c), color_b(c));
    } else {
        out_fmt(term, "\x1b[38;5;%dm", rgb_to_ansi256(c));
    }
}

static void out_bg(Terminal *term, uint32_t c)
{
    if (term->truecolor) {
        out_fmt(term, "\x1b[48;2;%d;%d;%dm",
                color_r(c), color_g(c), color_b(c));
    } else {
        out_fmt(term, "\x1b[48;5;%dm", rgb_to_ansi256(c));
    }
}

static bool write_all(int fd, const char *data, size_t len)
{
    while (len > 0) {
        ssize_t n = write(fd, data, len);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        data += n;
        len -= (size_t)n;
    }
    return true;
}

static void terminal_flush(Terminal *term)
{
    if (term->out_len > 0) {
        (void)write_all(term->out_fd, term->out, term->out_len);
        term->out_len = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Geometry and colour detection                                      */
/* ------------------------------------------------------------------ */

static void query_size(Terminal *term)
{
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    if (ioctl(term->out_fd, TIOCGWINSZ, &ws) == 0 &&
        ws.ws_col > 0 && ws.ws_row > 0) {
        term->cols = ws.ws_col;
        term->rows = ws.ws_row;
        return;
    }

    const char *env_cols = getenv("COLUMNS");
    const char *env_rows = getenv("LINES");
    int cols = env_cols ? atoi(env_cols) : 0;
    int rows = env_rows ? atoi(env_rows) : 0;
    if (cols < 20) cols = 80;
    if (rows < 8) rows = 24;
    term->cols = cols;
    term->rows = rows;
}

bool terminal_refresh_size(Terminal *term)
{
    int old_cols = term->cols;
    int old_rows = term->rows;
    query_size(term);
    return term->cols != old_cols || term->rows != old_rows;
}

static bool detect_truecolor(ColorMode mode)
{
    if (mode == COLOR_TRUECOLOR) return true;
    if (mode == COLOR_256) return false;

    const char *colorterm = getenv("COLORTERM");
    if (colorterm != NULL) {
        if (strstr(colorterm, "truecolor") != NULL ||
            strstr(colorterm, "24bit") != NULL) {
            return true;
        }
    }
    const char *term = getenv("TERM");
    if (term != NULL) {
        if (strstr(term, "direct") != NULL ||
            strstr(term, "truecolor") != NULL ||
            strstr(term, "kitty") != NULL) {
            return true;
        }
    }
    const char *program = getenv("TERM_PROGRAM");
    if (program != NULL) {
        if (strstr(program, "ghostty") != NULL ||
            strstr(program, "WezTerm") != NULL ||
            strstr(program, "kitty") != NULL) {
            return true;
        }
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Kitty keyboard protocol support                                    */
/* ------------------------------------------------------------------ */

static bool probe_kitty_keyboard(Terminal *term)
{
    static const char query[] = "\x1b[?u\x1b[c";
    if (!write_all(term->out_fd, query, sizeof(query) - 1)) return false;

    char buf[1024];
    size_t used = 0;
    double start = now_seconds();
    bool found = false;

    while (!found && now_seconds() - start < 0.16) {
        struct pollfd pfd;
        pfd.fd = term->in_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int wait_ms = 35;
        int pr = poll(&pfd, 1, wait_ms);
        if (pr < 0) {
            if (errno == EINTR) {
                if (g_quit_signal) break;
                continue;
            }
            break;
        }
        if (pr == 0) continue;
        if (!(pfd.revents & POLLIN)) continue;

        ssize_t n = read(term->in_fd, buf + used, sizeof(buf) - used - 1);
        if (n <= 0) break;
        used += (size_t)n;
        buf[used] = '\0';

        for (size_t i = 0; i + 3 < used; ++i) {
            if ((unsigned char)buf[i] != 0x1b) continue;
            if (buf[i + 1] != '[' || buf[i + 2] != '?') continue;
            size_t j = i + 3;
            while (j < used && buf[j] >= '0' && buf[j] <= '9') j++;
            if (j < used && buf[j] == 'u') {
                found = true;
                break;
            }
        }
    }

    /* Push flags 10 (report event types + report all keys as escape codes)
       onto the terminal's alternate-screen keyboard mode stack. */
    if (found) {
        (void)write_all(term->out_fd, "\x1b[>10u", 7);
    }
    return found;
}

/* ------------------------------------------------------------------ */
/* Input                                                              */
/* ------------------------------------------------------------------ */

static bool is_action_key(KeyId key)
{
    switch (key) {
    case VCKEY_INTERACT:
    case VCKEY_MAP:
    case VCKEY_HELP:
    case VCKEY_PAUSE:
    case VCKEY_RESTART:
    case VCKEY_QUIT:
        return true;
    default:
        return false;
    }
}

static bool is_movement_key(KeyId key)
{
    switch (key) {
    case VCKEY_FORWARD:
    case VCKEY_BACK:
    case VCKEY_STRAFE_LEFT:
    case VCKEY_STRAFE_RIGHT:
    case VCKEY_TURN_LEFT:
    case VCKEY_TURN_RIGHT:
    case VCKEY_SPRINT:
        return true;
    default:
        return false;
    }
}

static void key_press(Terminal *term, InputState *input, KeyId key,
                      bool repeat, double now)
{
    if (key < 0 || key >= VCKEY_COUNT) return;
    bool was_down = term->key_down[key];
    term->key_down[key] = true;
    term->last_seen[key] = now;

    if (!was_down && !repeat) {
        input->any_pressed = true;
        if (is_action_key(key)) {
            if (key == VCKEY_QUIT) {
                input->pressed[key] = true;
                term->last_action[key] = now;
            } else if (now - term->last_action[key] > 0.18) {
                input->pressed[key] = true;
                term->last_action[key] = now;
            }
        }
    }
}

static void key_release(Terminal *term, KeyId key)
{
    if (key < 0 || key >= VCKEY_COUNT) return;
    term->key_down[key] = false;
}

static int key_from_char(char c)
{
    switch (c) {
    case 'w': return VCKEY_FORWARD;
    case 's': return VCKEY_BACK;
    case 'a': return VCKEY_STRAFE_LEFT;
    case 'd': return VCKEY_STRAFE_RIGHT;
    case 'm': return VCKEY_MAP;
    case 'e': return VCKEY_INTERACT;
    case 'h': return VCKEY_HELP;
    case 'p': return VCKEY_PAUSE;
    case 'r': return VCKEY_RESTART;
    case 'q': return VCKEY_QUIT;
    case ' ': return VCKEY_INTERACT;
    case '\r':
    case '\n': return VCKEY_INTERACT;
    default: return -1;
    }
}

static int key_from_arrow(char final)
{
    switch (final) {
    case 'A': return VCKEY_FORWARD;
    case 'B': return VCKEY_BACK;
    case 'C': return VCKEY_TURN_RIGHT;
    case 'D': return VCKEY_TURN_LEFT;
    default: return -1;
    }
}

static int key_from_kitty_code(unsigned long code)
{
    switch (code) {
    case 32:   return VCKEY_INTERACT;
    case 13:   return VCKEY_INTERACT;
    case 10:   return VCKEY_INTERACT;
    case 27:   return VCKEY_QUIT;
    case 81:
    case 113:  return VCKEY_QUIT;
    case 87:
    case 119:  return VCKEY_FORWARD;
    case 83:
    case 115:  return VCKEY_BACK;
    case 65:
    case 97:   return VCKEY_STRAFE_LEFT;
    case 68:
    case 100:  return VCKEY_STRAFE_RIGHT;
    case 69:
    case 101:  return VCKEY_INTERACT;
    case 77:
    case 109:  return VCKEY_MAP;
    case 72:
    case 104:  return VCKEY_HELP;
    case 80:
    case 112:  return VCKEY_PAUSE;
    case 82:
    case 114:  return VCKEY_RESTART;
    case 57441:
    case 57447: return VCKEY_SPRINT;
    default:   return -1;
    }
}

static int parse_event_type(const char *mods, size_t len)
{
    for (size_t i = 0; i < len; ++i) {
        if (mods[i] == ':') {
            int event = atoi(mods + i + 1);
            return event > 0 ? event : 1;
        }
    }
    return 1;
}

static int parse_modifier_value(const char *mods, size_t len)
{
    size_t end = 0;
    while (end < len && mods[end] != ':') end++;
    char temp[32];
    size_t n = end < sizeof(temp) - 1 ? end : sizeof(temp) - 1;
    memcpy(temp, mods, n);
    temp[n] = '\0';
    return atoi(temp);
}

static void handle_csi(Terminal *term, InputState *input,
                       const char *params, size_t len, char final,
                       double now)
{
    if (final == 'A' || final == 'B' || final == 'C' || final == 'D') {
        int key = key_from_arrow(final);
        if (key < 0) return;

        int event = 1;
        const char *semi = memchr(params, ';', len);
        if (semi != NULL) {
            size_t offset = (size_t)(semi - params) + 1;
            event = parse_event_type(params + offset, len - offset);
        }
        if (event == 3) {
            key_release(term, (KeyId)key);
        } else {
            key_press(term, input, (KeyId)key, event == 2, now);
        }
        return;
    }

    if (final == 'u') {
        if (len == 0 || params[0] == '?') return;

        size_t first_end = 0;
        while (first_end < len && params[first_end] != ';' &&
               params[first_end] != ':') {
            first_end++;
        }
        char code_buf[32];
        size_t n = first_end < sizeof(code_buf) - 1 ? first_end : sizeof(code_buf) - 1;
        memcpy(code_buf, params, n);
        code_buf[n] = '\0';
        unsigned long code = strtoul(code_buf, NULL, 10);

        int mods = 0;
        int event = 1;
        const char *semi = memchr(params, ';', len);
        if (semi != NULL) {
            size_t offset = (size_t)(semi - params) + 1;
            mods = parse_modifier_value(params + offset, len - offset);
            event = parse_event_type(params + offset, len - offset);
        }

        bool ctrl = mods >= 1 && (((mods - 1) & 4) != 0);
        if (ctrl && code == 99) {
            if (event == 3) key_release(term, VCKEY_QUIT);
            else key_press(term, input, VCKEY_QUIT, false, now);
            return;
        }

        int key = key_from_kitty_code(code);
        if (key < 0) {
            if (event != 3) input->any_pressed = true;
            return;
        }
        if (event == 3) {
            key_release(term, (KeyId)key);
        } else {
            key_press(term, input, (KeyId)key, event == 2, now);
        }
        return;
    }

    /* Control sequences we do not use (home/end/F-keys/etc.) are ignored. */
}

static void process_plain_char(Terminal *term, InputState *input,
                               unsigned char c, double now)
{
    if (c == 3) {
        key_press(term, input, VCKEY_QUIT, false, now);
        return;
    }
    if (c == 0x1b) {
        key_press(term, input, VCKEY_QUIT, false, now);
        return;
    }

    int key = key_from_char((char)tolower((int)c));
    if (key < 0) {
        input->any_pressed = true;
        return;
    }

    bool shifted = c >= 'A' && c <= 'Z';
    key_press(term, input, (KeyId)key, false, now);

    /* In legacy terminals Shift+W arrives as a plain uppercase W.  Treat
       uppercase movement as sprint in that case. */
    if (shifted && is_movement_key((KeyId)key)) {
        key_press(term, input, VCKEY_SPRINT, false, now);
    }
}

static void parse_input(Terminal *term, InputState *input, double now)
{
    size_t i = 0;
    while (i < term->in_len) {
        unsigned char c = term->inbuf[i];

        if (c == 0x1b) {
            if (i + 1 >= term->in_len) break;

            if (term->inbuf[i + 1] == '[') {
                size_t j = i + 2;
                while (j < term->in_len) {
                    unsigned char b = term->inbuf[j];
                    if (b >= 0x40 && b <= 0x7e) break;
                    j++;
                }
                if (j >= term->in_len) break;
                char final = (char)term->inbuf[j];
                handle_csi(term, input,
                           (const char *)term->inbuf + i + 2,
                           j - (i + 2), final, now);
                i = j + 1;
                term->pending_escape_at = 0.0;
                continue;
            }

            if (term->inbuf[i + 1] == 'O') {
                if (i + 2 >= term->in_len) break;
                char final = (char)term->inbuf[i + 2];
                int key = key_from_arrow(final);
                if (key >= 0) key_press(term, input, (KeyId)key, false, now);
                i += 3;
                term->pending_escape_at = 0.0;
                continue;
            }

            /* ESC followed by an Alt-modified byte. */
            process_plain_char(term, input, 0x1b, now);
            i += 1;
            continue;
        }

        if (c >= 0x80) {
            int extra = 0;
            if ((c & 0xe0u) == 0xc0u) extra = 1;
            else if ((c & 0xf0u) == 0xe0u) extra = 2;
            else if ((c & 0xf8u) == 0xf0u) extra = 3;
            i += (size_t)(1 + extra);
            if (i > term->in_len) i = term->in_len;
            continue;
        }

        process_plain_char(term, input, c, now);
        i++;
    }

    if (i > 0) {
        memmove(term->inbuf, term->inbuf + i, term->in_len - i);
        term->in_len -= i;
    }

    if (term->in_len > 0 && term->inbuf[0] == 0x1b) {
        if (term->pending_escape_at == 0.0) term->pending_escape_at = now;
    } else {
        term->pending_escape_at = 0.0;
    }
}

static void poll_escape_timeout(Terminal *term, InputState *input, double now)
{
    if (term->in_len == 1 && term->inbuf[0] == 0x1b &&
        term->pending_escape_at > 0.0 &&
        now - term->pending_escape_at > 0.035) {
        key_press(term, input, VCKEY_QUIT, false, now);
        term->in_len = 0;
        term->pending_escape_at = 0.0;
    } else if (term->in_len > 1 && term->inbuf[0] == 0x1b &&
               term->pending_escape_at > 0.0 &&
               now - term->pending_escape_at > 0.30) {
        /* A malformed or truncated escape sequence should never wedge the
           input queue. */
        term->in_len = 0;
        term->pending_escape_at = 0.0;
    }
}

void terminal_poll(Terminal *term, InputState *input, double timeout_seconds)
{
    memset(input, 0, sizeof(*input));
    double now = now_seconds();

    if (timeout_seconds < 0.0) timeout_seconds = 0.0;
    if (timeout_seconds > 1.0) timeout_seconds = 1.0;
    int timeout_ms = (int)(timeout_seconds * 1000.0);
    if (timeout_ms < 0) timeout_ms = 0;

    poll_escape_timeout(term, input, now);

    bool first_poll = true;
    for (int guard = 0; guard < 16; ++guard) {
        int wait_ms = first_poll ? timeout_ms : 0;
        first_poll = false;

        struct pollfd pfd;
        pfd.fd = term->in_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int pr = poll(&pfd, 1, wait_ms);
        if (pr < 0) {
            if (errno == EINTR) {
                if (g_quit_signal) break;
                continue;
            }
            break;
        }
        if (pr == 0) break;
        if (!(pfd.revents & POLLIN)) break;

        char temp[1024];
        ssize_t n = read(term->in_fd, temp, sizeof(temp));
        if (n == 0) {
            g_quit_signal = 1;
            break;
        }
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            g_quit_signal = 1;
            break;
        }

        if ((size_t)n > ESC_BUF_SIZE - term->in_len) {
            parse_input(term, input, now);
        }
        size_t space = ESC_BUF_SIZE - term->in_len;
        size_t take = (size_t)n < space ? (size_t)n : space;
        if (take > 0) {
            memcpy(term->inbuf + term->in_len, temp, take);
            term->in_len += take;
            parse_input(term, input, now);
        }
        now = now_seconds();
        if (!term->kitty_keys) {
            /* In a legacy terminal there are no key-up events. */
            for (int k = 0; k < VCKEY_COUNT; ++k) {
                if (term->key_down[k] &&
                    now - term->last_seen[k] > 0.16) {
                    term->key_down[k] = false;
                }
            }
        }
    }

    if (!term->kitty_keys) {
        now = now_seconds();
        for (int k = 0; k < VCKEY_COUNT; ++k) {
            if (term->key_down[k] &&
                now - term->last_seen[k] > 0.16) {
                term->key_down[k] = false;
            }
        }
    }

    poll_escape_timeout(term, input, now);

    for (int k = 0; k < VCKEY_COUNT; ++k) {
        if (term->key_down[k]) input->held[k] = true;
    }
}

static void reset_input_state(Terminal *term)
{
    memset(term->key_down, 0, sizeof(term->key_down));
    memset(term->last_seen, 0, sizeof(term->last_seen));
    memset(term->last_action, 0, sizeof(term->last_action));
    term->in_len = 0;
    term->pending_escape_at = 0.0;
}

/* ------------------------------------------------------------------ */
/* HUD and frame presentation                                         */
/* ------------------------------------------------------------------ */

static int clipped_strlen(const char *s, int max_len)
{
    int len = (int)strlen(s);
    if (len > max_len) len = max_len;
    if (len < 0) len = 0;
    return len;
}

static void out_clipped(Terminal *term, const char *s, int len)
{
    if (len <= 0) return;
    size_t actual = strlen(s);
    size_t n = (size_t)len < actual ? (size_t)len : actual;
    out_bytes(term, s, n);
}

static void draw_hud(Terminal *term, const Hud *hud)
{
    const uint32_t bg = color_rgb(9, 12, 19);
    const uint32_t title_color = color_rgb(103, 232, 210);
    const uint32_t normal = color_rgb(198, 212, 228);
    const uint32_t alert = color_rgb(255, 184, 92);
    const uint32_t hint_color = color_rgb(108, 124, 145);

    int width = term->cols;
    if (width < 1) return;
    int row = term->rows;

    out_cursor(term, row, 1);
    out_bg(term, bg);
    out_fg(term, bg);
    out_spaces(term, width);

    const char *title = hud->title[0] ? hud->title : "VOIDCASTER";
    const char *status = hud->status;
    const char *hint = hud->hint;

    int title_len = clipped_strlen(title, width);
    int title_col = 2;
    if (title_len > 0 && title_col - 1 + title_len < width) {
        out_cursor(term, row, title_col);
        out_bg(term, bg);
        out_fg(term, title_color);
        out_str(term, "\x1b[1m");
        out_clipped(term, title, title_len);
        out_str(term, "\x1b[22m");
    }

    int title_end = title_col + title_len;
    int hint_len = hint[0] ? (int)strlen(hint) : 0;
    int hint_col = width - hint_len + 1;
    bool show_hint = hint_len > 0 && width >= 76 &&
                     hint_col > title_end + 18;
    int status_len = (int)strlen(status);

    int area_start = title_end + 3;
    int area_end = show_hint ? hint_col - 3 : width - 1;
    int avail = area_end - area_start + 1;

    /* A long status message is more important than the control hint. */
    if (show_hint && status_len > avail) {
        int full_end = width - 1;
        int full_avail = full_end - area_start + 1;
        if (status_len <= full_avail) {
            show_hint = false;
            area_end = full_end;
            avail = full_avail;
        }
    }

    if (show_hint) {
        out_cursor(term, row, hint_col);
        out_bg(term, bg);
        out_fg(term, hint_color);
        out_clipped(term, hint, hint_len);
    }

    if (avail >= 8 && status_len > 0) {
        int slen = status_len;
        if (slen > avail) slen = avail;
        int status_col = area_start + (avail - slen) / 2;
        if (status_col < area_start) status_col = area_start;
        out_cursor(term, row, status_col);
        out_bg(term, bg);
        out_fg(term, hud->alert ? alert : normal);
        out_clipped(term, status, slen);
    }

    out_str(term, "\x1b[0m");
    terminal_flush(term);
}

void terminal_present(Terminal *term, const Canvas *canvas, const Hud *hud)
{
    if (!term->active || canvas == NULL || hud == NULL) return;
    if (term->cols < 2 || term->rows < 3) return;

    size_t need = (size_t)term->cols * (size_t)term->rows * 56u + 4096u;
    if (!out_reserve(term, need)) return;
    term->out_len = 0;

    int video_rows = term->rows - 1;
    int canvas_w = canvas->width;
    int canvas_h = canvas->height;
    uint32_t fg_cache = 0xffffffffu;
    uint32_t bg_cache = 0xffffffffu;
    uint32_t empty = color_rgb(4, 5, 10);
    static const char glyph[] = "\xe2\x96\x80"; /* U+2580 upper half block */

    for (int row = 0; row < video_rows; ++row) {
        out_cursor(term, row + 1, 1);
        int py0 = row * 2;
        int py1 = py0 + 1;

        for (int x = 0; x < term->cols; ++x) {
            uint32_t top = empty;
            uint32_t bottom = empty;
            if (x < canvas_w) {
                if (py0 < canvas_h) {
                    top = canvas->pixels[(size_t)py0 * (size_t)canvas_w + (size_t)x];
                }
                if (py1 < canvas_h) {
                    bottom = canvas->pixels[(size_t)py1 * (size_t)canvas_w + (size_t)x];
                }
            }

            if (top != fg_cache) {
                out_fg(term, top);
                fg_cache = top;
            }
            if (bottom != bg_cache) {
                out_bg(term, bottom);
                bg_cache = bottom;
            }
            out_bytes(term, glyph, sizeof(glyph) - 1);
        }
    }

    draw_hud(term, hud);
}

/* ------------------------------------------------------------------ */
/* Full-screen terminal screens                                       */
/* ------------------------------------------------------------------ */

static void write_screen(Terminal *term)
{
    terminal_flush(term);
}

static bool wait_any_key(Terminal *term)
{
    reset_input_state(term);
    for (;;) {
        if (g_quit_signal) return false;
        InputState input;
        terminal_poll(term, &input, 0.10);
        if (input.any_pressed) {
            reset_input_state(term);
            return true;
        }
    }
}

void terminal_clear_screen(Terminal *term)
{
    if (!term->active) return;
    term->out_len = 0;
    out_str(term, "\x1b[0m\x1b[2J\x1b[H");
    terminal_flush(term);
}

void terminal_show_help(Terminal *term)
{
    if (!term->active) return;
    term->out_len = 0;

    const uint32_t bg = color_rgb(6, 8, 14);
    const uint32_t mint = color_rgb(103, 232, 210);
    const uint32_t amber = color_rgb(245, 186, 101);
    const uint32_t text = color_rgb(198, 211, 226);
    const uint32_t dim = color_rgb(115, 129, 148);
    const uint32_t line = color_rgb(48, 70, 81);

    out_bg(term, bg);
    out_fg(term, bg);
    out_str(term, "\x1b[2J\x1b[H");

    int left = 4;
    if (term->cols > 90) left = (term->cols - 78) / 2;
    bool compact = term->rows < 22;
    int top = compact ? 1 : (term->rows - 20) / 2 + 1;
    if (top < 1) top = 1;
    int key_start = compact ? top + 2 : top + 3;

    static const char *const keys[] = {
        "W / UP        walk forward",
        "S / DOWN      walk backward",
        "A / D         strafe left / right",
        "LEFT / RIGHT  turn",
        "SHIFT         sprint",
        "SPACE / E     use a door",
        "M             map",
        "P             pause",
        "H             controls",
        "R             restart",
        "Q / ESC       leave"
    };

    int rule_row = key_start + ARRAY_LEN(keys) + (compact ? 0 : 1);

    out_cursor(term, top, left);
    out_fg(term, mint);
    out_str(term, "\x1b[1mVOIDCASTER\x1b[22m");
    out_fg(term, dim);
    out_str(term, "  /  CONTROL RELIQUARY");

    out_cursor(term, top + 1, left);
    out_fg(term, line);
    for (int i = 0; i < clampi(term->cols - left - 2, 20, 74); ++i) {
        out_char(term, '-');
    }

    for (int i = 0; i < ARRAY_LEN(keys); ++i) {
        int row = key_start + i;
        if (row >= term->rows - 1) break;
        out_cursor(term, row, left);
        const char *s = keys[i];
        int split = 14;
        out_fg(term, amber);
        out_clipped(term, s, split);
        out_fg(term, text);
        out_str(term, s + split);
    }

    if (rule_row < term->rows) {
        out_cursor(term, rule_row, left);
        out_fg(term, line);
        for (int i = 0; i < clampi(term->cols - left - 2, 20, 74); ++i) {
            out_char(term, '-');
        }
    }
    if (rule_row + 1 < term->rows) {
        out_cursor(term, rule_row + 1, left);
        out_fg(term, text);
        out_str(term, "Find three shards, then enter the north gate.");
    }
    if (!compact && rule_row + 2 < term->rows) {
        out_cursor(term, rule_row + 2, left);
        out_fg(term, dim);
        out_str(term, "Larger terminal = more rays. No assets, no GPU.");
    }

    int press_row = compact ? rule_row + 3 : rule_row + 4;
    if (press_row < term->rows) {
        out_cursor(term, press_row, left);
        out_fg(term, mint);
        out_str(term, "Press any key to return.");
    }

    write_screen(term);
    (void)wait_any_key(term);
    terminal_clear_screen(term);
}

bool terminal_show_ending(Terminal *term, int shards, int doors_opened,
                          double seconds)
{
    if (!term->active) return false;
    reset_input_state(term);

    term->out_len = 0;
    const uint32_t bg = color_rgb(6, 8, 14);
    const uint32_t mint = color_rgb(114, 246, 220);
    const uint32_t lavender = color_rgb(187, 153, 255);
    const uint32_t amber = color_rgb(251, 193, 106);
    const uint32_t text = color_rgb(201, 214, 228);
    const uint32_t dim = color_rgb(114, 128, 148);

    out_bg(term, bg);
    out_fg(term, bg);
    out_str(term, "\x1b[2J\x1b[H");

    int cols = term->cols;
    int left = cols > 20 ? (cols - 52) / 2 : 1;
    if (left < 2) left = 2;
    int top = term->rows > 18 ? (term->rows - 13) / 2 + 1 : 2;

    out_cursor(term, top, left);
    out_fg(term, mint);
    out_str(term, "\x1b[1mT H E   G A T E   O P E N S\x1b[22m");
    out_cursor(term, top + 2, left);
    out_fg(term, lavender);
    out_str(term, "The reliquary exhales.  You step beyond the map.");
    out_cursor(term, top + 4, left);
    out_fg(term, text);
    out_fmt(term, "Shards recovered   %d / 3", shards);
    out_cursor(term, top + 5, left);
    out_fmt(term, "Doors disturbed    %d", doors_opened);
    out_cursor(term, top + 6, left);
    int mins = (int)seconds / 60;
    int secs = (int)seconds % 60;
    out_fmt(term, "Time in the dark   %02d:%02d", mins, secs);
    out_cursor(term, top + 8, left);
    out_fg(term, amber);
    out_str(term, "[R] descend again     [Q] leave the terminal");
    out_cursor(term, top + 10, left);
    out_fg(term, dim);
    out_str(term, "VOIDCASTER / software raycaster / 2026");
    write_screen(term);

    for (;;) {
        if (g_quit_signal) return false;
        InputState input;
        terminal_poll(term, &input, 0.10);
        if (input.pressed[VCKEY_RESTART]) {
            reset_input_state(term);
            terminal_clear_screen(term);
            return true;
        }
        if (input.pressed[VCKEY_QUIT]) {
            reset_input_state(term);
            terminal_clear_screen(term);
            return false;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Lifecycle                                                          */
/* ------------------------------------------------------------------ */

bool terminal_init(Terminal *term, ColorMode color_mode)
{
    memset(term, 0, sizeof(*term));
    term->in_fd = STDIN_FILENO;
    term->out_fd = STDOUT_FILENO;

    if (!isatty(term->in_fd) || !isatty(term->out_fd)) {
        fprintf(stderr, "voidcaster: both stdin and stdout must be a terminal "
                        "(use --snapshot for headless rendering)\n");
        return false;
    }

    if (tcgetattr(term->in_fd, &term->saved_termios) != 0) {
        fprintf(stderr, "voidcaster: cannot read terminal attributes: %s\n",
                strerror(errno));
        return false;
    }

    struct termios raw = term->saved_termios;
    cfmakeraw(&raw);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(term->in_fd, TCSAFLUSH, &raw) != 0) {
        fprintf(stderr, "voidcaster: cannot enter raw mode: %s\n",
                strerror(errno));
        return false;
    }

    term->truecolor = detect_truecolor(color_mode);
    term->out_cap = 65536;
    term->out = malloc(term->out_cap);
    if (term->out == NULL) {
        tcsetattr(term->in_fd, TCSAFLUSH, &term->saved_termios);
        return false;
    }

    static const char enter[] =
        "\x1b[?1049h"   /* alternate screen */
        "\x1b[?25l"     /* hide cursor */
        "\x1b[?7l"      /* disable auto-wrap */
        "\x1b[2J\x1b[H"
        "\x1b]0;VOIDCASTER\x07";
    if (!write_all(term->out_fd, enter, sizeof(enter) - 1)) {
        tcsetattr(term->in_fd, TCSAFLUSH, &term->saved_termios);
        free(term->out);
        term->out = NULL;
        return false;
    }

    term->alt_screen = true;
    term->kitty_keys = probe_kitty_keyboard(term);
    query_size(term);
    term->active = true;
    terminal_install_signals();
    return true;
}

void terminal_shutdown(Terminal *term)
{
    if (!term->active) {
        if (term->out != NULL) {
            free(term->out);
            term->out = NULL;
        }
        return;
    }

    term->out_len = 0;
    out_str(term, "\x1b[0m");
    if (term->kitty_keys) {
        out_str(term, "\x1b[<1u"); /* pop keyboard flags */
    }
    out_str(term, "\x1b[?7h");    /* wrap on */
    out_str(term, "\x1b[?25h");   /* cursor visible */
    if (term->alt_screen) {
        out_str(term, "\x1b[?1049l");
        term->alt_screen = false;
    }
    terminal_flush(term);

    tcsetattr(term->in_fd, TCSAFLUSH, &term->saved_termios);
    free(term->out);
    term->out = NULL;
    term->out_cap = 0;
    term->active = false;
}
