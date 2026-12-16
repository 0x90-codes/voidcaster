/*
 * VOIDCASTER - single-file edition
 *
 * The complete engine and game in one C11 translation unit.
 * Generated from the modular sources in src/ by tools/amalgamate.py.
 * Edit the sources under src/, then run `make amalgamate`.
 *
 * Build:
 *   cc -std=c11 -O2 voidcaster.c -lm -o voidcaster-single
 *
 * Run:
 *   ./voidcaster-single
 *
 * Headless:
 *   ./voidcaster-single --snapshot chamber.ppm --width 960 --height 540
 *   ./voidcaster-single --bench 200 --width 640 --height 360
 */

#define _DEFAULT_SOURCE

#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <sys/ioctl.h>


/* ==========================================================================
 * src/common.h
 * ========================================================================== */

/*
 * VOIDCASTER - common helpers
 *
 * A small, asset-free software renderer.  Colours are packed as 0x00RRGGBB
 * in the framebuffer.  Sprite textures additionally use the high byte as
 * straight alpha (0xAARRGGBB).
 */
#ifndef VOIDCASTER_COMMON_H
#define VOIDCASTER_COMMON_H


#define VC_PI 3.14159265358979323846f
#define VC_TAU 6.28318530717958647692f
#define ARRAY_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

typedef struct {
    float x;
    float y;
} Vec2;

static inline uint32_t color_rgb(int r, int g, int b)
{
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t color_rgba(int r, int g, int b, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return ((uint32_t)a << 24) | color_rgb(r, g, b);
}

static inline int color_r(uint32_t c)
{
    return (int)((c >> 16) & 0xffu);
}

static inline int color_g(uint32_t c)
{
    return (int)((c >> 8) & 0xffu);
}

static inline int color_b(uint32_t c)
{
    return (int)(c & 0xffu);
}

static inline int color_a(uint32_t c)
{
    return (int)((c >> 24) & 0xffu);
}

static inline uint32_t color_scale(uint32_t c, float s)
{
    if (s < 0.0f) s = 0.0f;
    if (s > 16.0f) s = 16.0f;
    return color_rgb((int)((float)color_r(c) * s + 0.5f),
                     (int)((float)color_g(c) * s + 0.5f),
                     (int)((float)color_b(c) * s + 0.5f));
}

static inline uint32_t color_tint(uint32_t c, float r, float g, float b)
{
    if (r < 0.0f) r = 0.0f;
    if (g < 0.0f) g = 0.0f;
    if (b < 0.0f) b = 0.0f;
    if (r > 16.0f) r = 16.0f;
    if (g > 16.0f) g = 16.0f;
    if (b > 16.0f) b = 16.0f;
    return color_rgb((int)((float)color_r(c) * r + 0.5f),
                     (int)((float)color_g(c) * g + 0.5f),
                     (int)((float)color_b(c) * b + 0.5f));
}

static inline uint32_t color_mix(uint32_t a, uint32_t b, float t)
{
    if (t <= 0.0f) return a & 0x00ffffffu;
    if (t >= 1.0f) return b & 0x00ffffffu;
    float inv = 1.0f - t;
    return color_rgb((int)((float)color_r(a) * inv + (float)color_r(b) * t + 0.5f),
                     (int)((float)color_g(a) * inv + (float)color_g(b) * t + 0.5f),
                     (int)((float)color_b(a) * inv + (float)color_b(b) * t + 0.5f));
}

static inline float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float clamp01(float v)
{
    return clampf(v, 0.0f, 1.0f);
}

static inline float lerpf(float a, float b, float t)
{
    return a + (b - a) * t;
}

static inline float smoothstepf(float t)
{
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

static inline float fractf(float v)
{
    return v - floorf(v);
}

static inline float minf(float a, float b)
{
    return a < b ? a : b;
}

static inline float maxf(float a, float b)
{
    return a > b ? a : b;
}

static inline int clampi(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float vec_len(Vec2 v)
{
    return sqrtf(v.x * v.x + v.y * v.y);
}

static inline Vec2 vec_make(float x, float y)
{
    Vec2 v;
    v.x = x;
    v.y = y;
    return v;
}

/*
 * A tiny integer avalanche hash.  Used for texture grain, stars, film grain
 * and procedural animation.  Deterministic on every platform because all
 * operations are on fixed-width unsigned integers.
 */
static inline uint32_t hash_u32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static inline uint32_t hash2_u32(int x, int y, uint32_t seed)
{
    uint32_t ux = (uint32_t)x * 0x8da6b343u;
    uint32_t uy = (uint32_t)y * 0xd8163841u;
    return hash_u32(ux ^ uy ^ seed);
}

static inline float hash2_float(int x, int y, uint32_t seed)
{
    return (float)(hash2_u32(x, y, seed) & 0x00ffffffu) / 16777215.0f;
}

static inline float hash_float(uint32_t v)
{
    return (float)(hash_u32(v) & 0x00ffffffu) / 16777215.0f;
}

#endif /* VOIDCASTER_COMMON_H */

/* ==========================================================================
 * src/textures.h
 * ========================================================================== */

/*
 * VOIDCASTER - procedural texture atlas.
 *
 * All art is generated at startup.  No image files, fonts, or external
 * libraries are required.  Sprites are stored with straight alpha in the
 * most significant byte; wall/floor/ceiling textures are opaque.
 */
#ifndef VOIDCASTER_TEXTURES_H
#define VOIDCASTER_TEXTURES_H


#define TEX_SIZE 64
#define SPRITE_FRAMES 4

typedef enum {
    WALL_STONE = 0,
    WALL_BRICK,
    WALL_METAL,
    WALL_NEON,
    WALL_WOOD,
    WALL_DOOR,
    WALL_COUNT
} WallTexture;

typedef enum {
    FLOOR_STONE = 0,
    FLOOR_MOSS,
    FLOOR_METAL,
    FLOOR_WOOD,
    FLOOR_WATER,
    FLOOR_COUNT
} FloorTexture;

typedef enum {
    CEIL_STONE = 0,
    CEIL_MOSS,
    CEIL_METAL,
    CEIL_WOOD,
    CEIL_VOID,
    CEIL_COUNT
} CeilingTexture;

typedef enum {
    SPRITE_BRAZIER = 0,
    SPRITE_SHARD,
    SPRITE_PORTAL,
    SPRITE_KIND_COUNT
} SpriteKind;

typedef struct {
    int width;
    int height;
    uint32_t pixels[TEX_SIZE * TEX_SIZE];
} Texture;

typedef struct {
    Texture walls[WALL_COUNT];
    Texture floors[FLOOR_COUNT];
    Texture ceilings[CEIL_COUNT];
    Texture sprites[SPRITE_KIND_COUNT][SPRITE_FRAMES];
    uint32_t seed;
} Textures;

extern Textures g_textures;

void textures_init(uint32_t seed);
void textures_free(void);

uint32_t texture_sample_wrap(const Texture *tex, float u, float v);
uint32_t texture_sample_clamp(const Texture *tex, float u, float v);

#endif /* VOIDCASTER_TEXTURES_H */

/* ==========================================================================
 * src/world.h
 * ========================================================================== */

/*
 * VOIDCASTER - map, doors, sprites and collision.
 */
#ifndef VOIDCASTER_WORLD_H
#define VOIDCASTER_WORLD_H


#define WORLD_W 48
#define WORLD_H 28
#define MAX_DOORS 16
#define MAX_SPRITES 64
#define MAX_LIGHTS 32
#define PLAYER_RADIUS 0.20f

typedef struct {
    int x;
    int y;
    bool vertical;    /* true: plane x = x+0.5, false: plane y = y+0.5 */
    float openness;   /* 0 closed, 1 fully open */
    float target;
    bool moving;
} Door;

typedef struct {
    float x;
    float y;
    float z;
    float width;
    float height;
    SpriteKind kind;
    bool active;
    bool collected;
    float phase;
    int light_index;
} Sprite;

typedef struct {
    float x;
    float y;
    float r;
    float g;
    float b;
    float intensity;
    float radius;
    float phase;
    float flicker_speed;
    bool active;
    bool flicker;
} Light;

typedef struct {
    uint8_t walls[WORLD_H][WORLD_W];    /* 0 empty, otherwise WallTexture + 1 */
    uint8_t floors[WORLD_H][WORLD_W];
    uint8_t ceilings[WORLD_H][WORLD_W];
    int16_t door_ids[WORLD_H][WORLD_W];

    Door doors[MAX_DOORS];
    int door_count;
    Sprite sprites[MAX_SPRITES];
    int sprite_count;
    Light lights[MAX_LIGHTS];
    int light_count;

    Vec2 start;
    float start_angle;
    int portal_sprite;
    int portal_light;
    bool portal_awake;
    uint32_t seed;
    double time;
} World;

bool world_init(World *world, uint32_t seed);
void world_update(World *world, float dt);

bool world_is_solid(const World *world, int x, int y);
bool world_is_wall(const World *world, int x, int y);
bool world_can_stand(const World *world, float x, float y, float radius);

uint8_t world_floor_texture(const World *world, int x, int y);
uint8_t world_ceiling_texture(const World *world, int x, int y);
bool world_is_water(const World *world, float x, float y);
bool world_is_door_cell(const World *world, int x, int y);

int world_find_door_near(const World *world, Vec2 position, float angle,
                         float max_distance);
int world_toggle_door(World *world, int door_index);

bool world_try_collect_shard(World *world, Vec2 position);
void world_set_portal_awake(World *world, bool awake);
bool world_portal_reached(const World *world, Vec2 position);
int world_remaining_shards(const World *world);

#endif /* VOIDCASTER_WORLD_H */

/* ==========================================================================
 * src/render.h
 * ========================================================================== */

/*
 * VOIDCASTER - software renderer.
 */
#ifndef VOIDCASTER_RENDER_H
#define VOIDCASTER_RENDER_H


typedef struct {
    int width;
    int height;
    uint32_t *pixels;
    float *depth;
} Canvas;

typedef struct {
    Vec2 position;
    float angle;
    float fov_degrees;
    float eye_height;
    float bob;
    int shards_collected;
    bool portal_awake;
    bool draw_minimap;
    bool draw_crosshair;
    float flash;
    double time;
} RenderView;

bool canvas_init(Canvas *canvas, int width, int height);
bool canvas_resize(Canvas *canvas, int width, int height);
void canvas_free(Canvas *canvas);
void canvas_clear(Canvas *canvas, uint32_t color);

void render_scene(Canvas *canvas, const World *world, const RenderView *view);
bool canvas_write_ppm(const Canvas *canvas, const char *path);

#endif /* VOIDCASTER_RENDER_H */

/* ==========================================================================
 * src/terminal.h
 * ========================================================================== */

/*
 * VOIDCASTER - terminal frontend.
 *
 * Uses 24-bit ANSI colours when available and Unicode upper-half blocks.
 * Modern terminals that implement the kitty keyboard protocol get true
 * key-release events; legacy terminals use a short auto-release fallback.
 */
#ifndef VOIDCASTER_TERMINAL_H
#define VOIDCASTER_TERMINAL_H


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

/* ==========================================================================
 * src/textures.c
 * ========================================================================== */

/*
 * VOIDCASTER - procedural texture generation.
 *
 * Every surface is painted by code.  The style deliberately mixes low
 * resolution pixel art with a restrained phosphor/ember palette: cold
 * stone, oxidised metal, moss, old wood, cyan arcana and warm firelight.
 */

Textures g_textures;

static uint32_t g_seed = 0x51f15e5du;

static uint32_t tex_hash(int x, int y, int salt)
{
    return hash2_u32(x, y, g_seed + (uint32_t)salt * 0x9e3779b9u);
}

static float tex_noise(int x, int y, int salt)
{
    return (float)(tex_hash(x, y, salt) & 0xffffu) / 65535.0f;
}

static void tex_init(Texture *t)
{
    t->width = TEX_SIZE;
    t->height = TEX_SIZE;
    memset(t->pixels, 0, sizeof(t->pixels));
}

static void tex_set(Texture *t, int x, int y, uint32_t c)
{
    if (x < 0 || y < 0 || x >= t->width || y >= t->height) return;
    t->pixels[y * t->width + x] = c | 0xff000000u;
}

static void tex_blend(Texture *t, int x, int y, uint32_t src)
{
    if (x < 0 || y < 0 || x >= t->width || y >= t->height) return;

    uint32_t sa = (uint32_t)color_a(src);
    if (sa == 0) return;

    uint32_t *dstp = &t->pixels[y * t->width + x];
    uint32_t dst = *dstp;
    uint32_t da = (uint32_t)color_a(dst);
    uint32_t out_a = sa + (da * (255u - sa)) / 255u;
    if (out_a == 0) return;

    uint32_t sr = (uint32_t)color_r(src);
    uint32_t sg = (uint32_t)color_g(src);
    uint32_t sb = (uint32_t)color_b(src);
    uint32_t dr = (uint32_t)color_r(dst);
    uint32_t dg = (uint32_t)color_g(dst);
    uint32_t db = (uint32_t)color_b(dst);

    uint32_t r = (sr * sa + dr * da * (255u - sa) / 255u) / out_a;
    uint32_t g = (sg * sa + dg * da * (255u - sa) / 255u) / out_a;
    uint32_t b = (sb * sa + db * da * (255u - sa) / 255u) / out_a;
    *dstp = color_rgba((int)r, (int)g, (int)b, (int)out_a);
}

static void tex_rect(Texture *t, int x0, int y0, int x1, int y1, uint32_t c)
{
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            tex_set(t, x, y, c);
        }
    }
}

static void tex_hline(Texture *t, int x0, int x1, int y, uint32_t c)
{
    tex_rect(t, x0, y, x1, y, c);
}

static void tex_vline(Texture *t, int x, int y0, int y1, uint32_t c)
{
    tex_rect(t, x, y0, x, y1, c);
}

static void tex_glow(Texture *t, int cx, int cy, float radius, uint32_t c, int max_alpha)
{
    for (int y = (int)(cy - radius); y <= (int)(cy + radius); ++y) {
        for (int x = (int)(cx - radius); x <= (int)(cx + radius); ++x) {
            float dx = (float)(x - cx);
            float dy = (float)(y - cy);
            float d = sqrtf(dx * dx + dy * dy);
            if (d >= radius) continue;
            float k = 1.0f - d / radius;
            int a = (int)(k * k * (float)max_alpha);
            if (a <= 0) continue;
            tex_blend(t, x, y, color_rgba(color_r(c), color_g(c), color_b(c), a));
        }
    }
}

static void tex_disc(Texture *t, int cx, int cy, float radius, uint32_t c)
{
    for (int y = (int)(cy - radius - 1); y <= (int)(cy + radius + 1); ++y) {
        for (int x = (int)(cx - radius - 1); x <= (int)(cx + radius + 1); ++x) {
            float dx = (float)(x - cx);
            float dy = (float)(y - cy);
            if (dx * dx + dy * dy <= radius * radius) tex_set(t, x, y, c);
        }
    }
}

static uint32_t shade(uint32_t c, float k)
{
    if (k > 4.0f) k = 4.0f;
    if (k < 0.0f) k = 0.0f;
    int r = (int)((float)color_r(c) * k);
    int g = (int)((float)color_g(c) * k);
    int b = (int)((float)color_b(c) * k);
    return color_rgb(r, g, b);
}

static uint32_t add_color(uint32_t a, uint32_t b, float amount)
{
    int r = color_r(a) + (int)((float)color_r(b) * amount);
    int g = color_g(a) + (int)((float)color_g(b) * amount);
    int bch = color_b(a) + (int)((float)color_b(b) * amount);
    return color_rgb(r, g, bch);
}

/* ------------------------------------------------------------------ */
/* Walls                                                              */
/* ------------------------------------------------------------------ */

static void gen_stone_wall(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int row = y / 16;
            int offset = (row & 1) ? 16 : 0;
            int bx = (x + offset) % 32;
            int by = y % 16;
            bool mortar = (by < 2 || bx < 2);
            float n = tex_noise(x, y, 11);
            float n2 = tex_noise(x / 3, y / 3, 12);
            uint32_t c;

            if (mortar) {
                float m = 0.75f + n * 0.25f;
                c = color_rgb((int)(24.0f * m), (int)(28.0f * m), (int)(36.0f * m));
                if (by == 0 && n2 > 0.79f) {
                    c = add_color(c, color_rgb(20, 44, 30), 0.5f);
                }
            } else {
                int brick_index = row * 3 + bx / 32;
                float bh = hash_float((uint32_t)(brick_index * 97 + row * 13) + g_seed);
                float base = 0.76f + bh * 0.30f + (n - 0.5f) * 0.10f;
                c = color_rgb((int)(62.0f * base), (int)(68.0f * base),
                              (int)(82.0f * base));
                if (by == 2 || bx == 2) c = shade(c, 1.10f);
                if (by == 15 || bx == 31) c = shade(c, 0.76f);
                if (by > 10) c = shade(c, 1.0f - (float)(by - 10) * 0.018f);
                if (n2 < 0.10f) c = shade(c, 0.84f);
                if (n2 > 0.94f) c = add_color(c, color_rgb(28, 39, 52), 0.45f);
                if (bh > 0.91f && (x * 3 + y * 5) % 47 == 0) {
                    c = shade(c, 0.58f);
                }
            }
            tex_set(t, x, y, c);
        }
    }

    /* Faint mineral veins, a few per texture. */
    for (int v = 0; v < 3; ++v) {
        int sx = (int)(tex_noise(v, 0, 21) * 64.0f);
        int sy = (int)(tex_noise(v, 1, 22) * 64.0f);
        for (int i = 0; i < 18; ++i) {
            int x = (sx + i) & 63;
            int y = (sy + i / 3 + (int)(sinf((float)i * 0.8f) * 2.0f)) & 63;
            tex_set(t, x, y, add_color(color_rgb(78, 84, 98), color_rgb(18, 32, 44), 0.5f));
        }
    }

    tex_hline(t, 0, 63, 0, color_rgb(24, 28, 38));
    tex_hline(t, 0, 63, 1, color_rgb(45, 50, 62));
}

static void gen_brick_wall(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int row = y / 8;
            int offset = (row & 1) ? 8 : 0;
            int bx = (x + offset) % 16;
            int by = y % 8;
            bool mortar = by < 1 || bx < 1;
            float n = tex_noise(x, y, 31);
            float n2 = tex_noise(x / 2, y / 2, 32);
            uint32_t c;
            if (mortar) {
                float k = 0.78f + n * 0.2f;
                c = color_rgb((int)(49.0f * k), (int)(43.0f * k), (int)(38.0f * k));
                if (n > 0.80f) c = add_color(c, color_rgb(27, 20, 12), 0.3f);
            } else {
                int idx = row * 5 + bx / 16;
                float bh = hash_float((uint32_t)(idx * 131 + 7) + g_seed);
                float base = 0.74f + bh * 0.34f + (n - 0.5f) * 0.12f;
                c = color_rgb((int)(105.0f * base), (int)(47.0f * base),
                              (int)(39.0f * base));
                if (by == 1 || bx == 1) c = shade(c, 1.17f);
                if (by == 7 || bx == 15) c = shade(c, 0.72f);
                if (n2 > 0.90f) c = add_color(c, color_rgb(45, 23, 19), 0.6f);
                if (n2 < 0.08f) c = add_color(c, color_rgb(55, 54, 86), 0.34f);
                if (row == 5 && by > 4) c = shade(c, 1.0f - (float)(by - 4) * 0.04f);
            }
            tex_set(t, x, y, c);
        }
    }

    /* Sooty patches and a few pale mortar scratches. */
    for (int i = 0; i < 150; ++i) {
        int x = (int)(tex_noise(i, 2, 35) * 64.0f);
        int y = (int)(tex_noise(i, 3, 36) * 64.0f);
        if (tex_noise(i, 4, 37) > 0.72f) {
            tex_set(t, x, y, color_rgb(40, 31, 29));
        } else {
            tex_set(t, x, y, color_rgb(132, 69, 54));
        }
    }
}

static void gen_metal_wall(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 32;
            int py = y % 32;
            bool seam = px < 2 || py < 2;
            float n = tex_noise(x, y, 41);
            float brush = sinf((float)x * 0.62f + (float)y * 0.09f) * 0.5f + 0.5f;
            uint32_t c;
            if (seam) {
                float k = 0.72f + n * 0.18f;
                c = color_rgb((int)(20.0f * k), (int)(28.0f * k), (int)(30.0f * k));
            } else {
                float base = 0.72f + brush * 0.15f + n * 0.13f;
                c = color_rgb((int)(48.0f * base), (int)(62.0f * base),
                              (int)(64.0f * base));
                if (px == 2 || py == 2) c = shade(c, 1.23f);
                if (px == 31 || py == 31) c = shade(c, 0.68f);
                if (n > 0.93f) c = color_rgb(85, 112, 109);
                if (n < 0.04f) c = color_rgb(26, 34, 36);
            }
            tex_set(t, x, y, c);
        }
    }

    /* Rivets near each panel corner. */
    for (int py = 0; py < 64; py += 32) {
        for (int px = 0; px < 64; px += 32) {
            int rx[2] = {px + 5, px + 27};
            int ry[2] = {py + 5, py + 27};
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < 2; ++i) {
                    tex_disc(t, rx[i], ry[j], 1.7f, color_rgb(21, 29, 31));
                    tex_disc(t, rx[i] - 1, ry[j] - 1, 1.0f, color_rgb(96, 122, 120));
                    tex_set(t, rx[i] - 1, ry[j] - 1, color_rgb(139, 164, 157));
                }
            }
        }
    }

    /* A narrow cyan conduit across each panel. */
    for (int y = 43; y <= 46; ++y) {
        for (int x = 5; x < 59; ++x) {
            if ((x + y) % 9 == 0) continue;
            float edge = 1.0f - fabsf((float)y - 44.5f) * 0.18f;
            tex_set(t, x, y, shade(color_rgb(39, 171, 168), edge));
        }
    }
    for (int y = 41; y <= 48; ++y) {
        for (int x = 3; x < 61; ++x) {
            if (y >= 43 && y <= 46 && x >= 5 && x < 59) continue;
            float d = fabsf((float)y - 44.5f);
            if (d < 3.8f) {
                uint32_t c = tex_hash(x, y, 43) & 1u ? color_rgb(25, 70, 70)
                                                     : color_rgb(19, 53, 55);
                tex_set(t, x, y, c);
            }
        }
    }

    tex_hline(t, 0, 63, 0, color_rgb(12, 17, 18));
    tex_hline(t, 0, 63, 1, color_rgb(70, 91, 91));
    tex_vline(t, 0, 0, 63, color_rgb(14, 19, 20));
    tex_vline(t, 1, 0, 63, color_rgb(67, 88, 89));
}

static void gen_neon_wall(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 16;
            int py = y % 16;
            float n = tex_noise(x, y, 51);
            float n2 = tex_noise(x / 2, y / 2, 52);
            bool carved = (px < 1 || py < 1) && n2 > 0.45f;
            float base = 0.64f + n * 0.25f;
            uint32_t c = color_rgb((int)(19.0f * base), (int)(25.0f * base),
                                   (int)(38.0f * base));
            if (carved) c = color_rgb(8, 11, 18);
            if (px == 1 || py == 1) c = add_color(c, color_rgb(23, 45, 74), 0.45f);
            if (n2 > 0.93f) c = color_rgb(37, 48, 72);
            tex_set(t, x, y, c);
        }
    }

    /* Vertical violet reeds. */
    for (int x = 8; x < 64; x += 16) {
        for (int y = 3; y < 61; ++y) {
            float pulse = 0.55f + 0.45f * sinf((float)y * 0.16f + (float)x);
            tex_set(t, x, y, shade(color_rgb(78, 42, 110), 0.55f + pulse * 0.4f));
            if (y >= 10 && y < 55) {
                tex_set(t, x + 1, y, shade(color_rgb(41, 25, 63), 0.75f));
            }
        }
    }

    /* Horizontal cyan lit grooves. */
    for (int band = 0; band < 2; ++band) {
        int by = 18 + band * 27;
        for (int x = 3; x < 61; ++x) {
            float shimmer = 0.7f + 0.3f * sinf((float)x * 0.42f + (float)band);
            tex_set(t, x, by, shade(color_rgb(41, 226, 211), shimmer));
            tex_set(t, x, by + 1, shade(color_rgb(18, 116, 119), shimmer * 0.65f));
            uint32_t halo = color_rgb(12, 50, 54);
            tex_set(t, x, by - 1, add_color(tex_hash(x, by, 53) & 1 ? halo : color_rgb(10, 25, 30),
                                            color_rgb(13, 57, 57), 0.3f));
            tex_set(t, x, by + 2, color_rgb(10, 27, 30));
        }
    }

    /* Sparse rune glyphs built from short strokes. */
    static const int runes[4][6] = {
        {0, 0, 6, 0, 6, 7},
        {0, 0, 0, 7, 6, 7},
        {0, 3, 6, 3, 3, 7},
        {0, 0, 3, 7, 6, 4}
    };
    for (int i = 0; i < 4; ++i) {
        int ox = 18 + (i % 2) * 24;
        int oy = 29 + (i / 2) * 18;
        for (int s = 0; s < 3; ++s) {
            int x0 = ox + runes[i][s * 2];
            int y0 = oy + runes[i][s * 2 + 1];
            int x1 = ox + runes[i][(s * 2 + 2) % 6];
            int y1 = oy + runes[i][(s * 2 + 3) % 6];
            int steps = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
            if (steps < 1) steps = 1;
            for (int step = 0; step <= steps; ++step) {
                int x = x0 + (x1 - x0) * step / steps;
                int y = y0 + (y1 - y0) * step / steps;
                tex_set(t, x, y, color_rgb(31, 111, 108));
                tex_set(t, x + 1, y, color_rgb(14, 40, 44));
            }
        }
    }

    /* Dust and tiny stars. */
    for (int i = 0; i < 80; ++i) {
        int x = (int)(tex_noise(i, 10, 55) * 64.0f);
        int y = (int)(tex_noise(i, 11, 56) * 64.0f);
        if (tex_noise(i, 12, 57) > 0.78f) {
            tex_set(t, x, y, color_rgb(92, 117, 142));
        }
    }
}

static void gen_wood_wall(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 16;
            bool seam = px < 1;
            float n = tex_noise(x, y, 61);
            float n2 = tex_noise(x / 2, y, 62);
            float grain = sinf((float)y * 0.51f + n * 7.0f + (float)(x / 16) * 2.1f);
            grain = grain * 0.5f + 0.5f;
            uint32_t c;
            if (seam) {
                c = color_rgb(28, 20, 15);
            } else {
                float base = 0.68f + grain * 0.20f + n * 0.12f;
                c = color_rgb((int)(80.0f * base), (int)(51.0f * base),
                              (int)(29.0f * base));
                if (n2 > 0.91f) c = color_rgb(105, 70, 39);
                if (n2 < 0.06f) c = color_rgb(38, 26, 18);
                if (px == 1) c = shade(c, 1.16f);
                if (px == 15) c = shade(c, 0.66f);
                if (y % 16 == 8 && grain > 0.83f) c = shade(c, 0.78f);
            }
            tex_set(t, x, y, c);
        }
    }

    /* Knots. */
    for (int kx = 8; kx < 64; kx += 16) {
        int ky = 20 + (int)(tex_noise(kx, 0, 63) * 26.0f);
        for (int y = -3; y <= 3; ++y) {
            for (int x = -2; x <= 2; ++x) {
                float d = sqrtf((float)(x * x) * 1.7f + (float)(y * y));
                if (d < 2.6f) {
                    uint32_t c = d < 1.2f ? color_rgb(39, 25, 14)
                                          : color_rgb(62, 38, 20);
                    tex_set(t, kx + x, ky + y, c);
                }
            }
        }
    }

    /* Wrought-iron nails. */
    for (int x = 8; x < 64; x += 16) {
        tex_disc(t, x, 5, 1.3f, color_rgb(25, 25, 25));
        tex_set(t, x - 1, 4, color_rgb(112, 106, 84));
        tex_disc(t, x, 58, 1.3f, color_rgb(25, 25, 25));
        tex_set(t, x - 1, 57, color_rgb(112, 106, 84));
    }

    /* Dark beam shadow at the top and bottom. */
    tex_rect(t, 0, 0, 63, 1, color_rgb(29, 20, 13));
    tex_rect(t, 0, 62, 63, 63, color_rgb(26, 18, 12));
}

static void gen_door_wall(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            float n = tex_noise(x, y, 71);
            float edge = minf(minf((float)x, 63.0f - (float)x),
                              minf((float)y, 63.0f - (float)y));
            uint32_t c = color_rgb(33, 38, 42);
            if (edge < 4.0f) c = color_rgb(19, 23, 26);
            else if (edge < 6.0f) c = color_rgb(66, 74, 75);
            else {
                c = color_rgb((int)(39.0f + n * 16.0f),
                              (int)(45.0f + n * 16.0f),
                              (int)(47.0f + n * 14.0f));
                if (x >= 12 && x <= 51 && y >= 13 && y <= 50) {
                    c = color_rgb((int)(29.0f + n * 9.0f),
                                  (int)(35.0f + n * 10.0f),
                                  (int)(38.0f + n * 10.0f));
                    if (x == 12 || x == 51 || y == 13 || y == 50) {
                        c = color_rgb(81, 91, 88);
                    }
                }
            }
            tex_set(t, x, y, c);
        }
    }

    /* Bronze ribs and rivets. */
    tex_hline(t, 4, 59, 9, color_rgb(99, 78, 45));
    tex_hline(t, 4, 59, 54, color_rgb(99, 78, 45));
    for (int x = 7; x <= 56; x += 7) {
        tex_disc(t, x, 9, 0.9f, color_rgb(195, 157, 89));
        tex_disc(t, x, 54, 0.9f, color_rgb(195, 157, 89));
    }

    /* Central rune / window. */
    for (int y = 20; y <= 43; ++y) {
        int inset = abs(32 - y) / 2;
        int x0 = 22 + inset;
        int x1 = 42 - inset;
        tex_hline(t, x0, x1, y, y > 27 && y < 35 ? color_rgb(47, 153, 135)
                                                 : color_rgb(38, 82, 76));
    }
    tex_vline(t, 32, 18, 46, color_rgb(118, 219, 190));
    tex_hline(t, 26, 38, 30, color_rgb(151, 235, 205));
    tex_hline(t, 26, 38, 35, color_rgb(70, 138, 122));
    tex_disc(t, 32, 32, 2.0f, color_rgb(169, 248, 214));

    /* Ember flicker baked into the rune. */
    for (int i = 0; i < 18; ++i) {
        int x = 22 + (int)(tex_noise(i, 20, 73) * 21.0f);
        int y = 20 + (int)(tex_noise(i, 21, 74) * 24.0f);
        tex_set(t, x, y, color_rgb(249, 190, 103));
    }

    /* Grime at the base. */
    for (int y = 55; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            if (tex_noise(x, y, 75) > 0.55f) {
                uint32_t c = tex_hash(x, y, 76) & 1u ? color_rgb(22, 26, 24)
                                                     : color_rgb(31, 34, 28);
                tex_set(t, x, y, c);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Floors and ceilings                                                */
/* ------------------------------------------------------------------ */

static void gen_floor_stone(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int tx = x / 32;
            int ty = y / 32;
            int px = x % 32;
            int py = y % 32;
            bool seam = px < 2 || py < 2;
            float n = tex_noise(x, y, 81);
            float n2 = tex_noise(x / 3, y / 3, 82);
            float bh = hash_float((uint32_t)(ty * 8 + tx) + g_seed * 3u);
            uint32_t c;
            if (seam) {
                float k = 0.68f + n * 0.25f;
                c = color_rgb((int)(21.0f * k), (int)(24.0f * k), (int)(29.0f * k));
            } else {
                float base = 0.72f + bh * 0.20f + n * 0.10f;
                c = color_rgb((int)(48.0f * base), (int)(52.0f * base),
                              (int)(61.0f * base));
                if (px == 2 || py == 2) c = shade(c, 1.08f);
                if (px == 31 || py == 31) c = shade(c, 0.76f);
                if (n2 > 0.88f) c = add_color(c, color_rgb(56, 62, 71), 0.5f);
                if (n2 < 0.08f) c = shade(c, 0.7f);
            }
            tex_set(t, x, y, c);
        }
    }

    /* A brass-inlaid diamond on alternating tiles. */
    for (int ty = 0; ty < 2; ++ty) {
        for (int tx = 0; tx < 2; ++tx) {
            if (((tx + ty) & 1) != 0) continue;
            int cx = tx * 32 + 16;
            int cy = ty * 32 + 16;
            for (int d = 4; d <= 7; ++d) {
                uint32_t c = d == 7 ? color_rgb(59, 49, 33) : color_rgb(94, 77, 43);
                if (d == 6) c = color_rgb(137, 110, 57);
                tex_set(t, cx, cy - d, c);
                tex_set(t, cx, cy + d, c);
                tex_set(t, cx - d, cy, c);
                tex_set(t, cx + d, cy, c);
                for (int i = 1; i < d; ++i) {
                    tex_set(t, cx + i, cy - (d - i), c);
                    tex_set(t, cx - i, cy - (d - i), c);
                    tex_set(t, cx + i, cy + (d - i), c);
                    tex_set(t, cx - i, cy + (d - i), c);
                }
            }
            tex_set(t, cx, cy, color_rgb(146, 116, 54));
        }
    }

    /* Cracks. */
    for (int i = 0; i < 120; ++i) {
        int x = (int)(tex_noise(i, 30, 83) * 64.0f);
        int y = (int)(tex_noise(i, 31, 84) * 64.0f);
        if (tex_noise(i, 32, 85) > 0.82f) tex_set(t, x, y, color_rgb(25, 28, 33));
    }
}

static void gen_floor_moss(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 32;
            int py = y % 32;
            bool seam = px < 2 || py < 2;
            float n = tex_noise(x, y, 91);
            float n2 = tex_noise(x / 2, y / 2, 92);
            uint32_t c;
            if (seam) {
                c = color_rgb(28, 33, 25);
            } else {
                float base = 0.66f + n * 0.23f;
                c = color_rgb((int)(46.0f * base), (int)(52.0f * base),
                              (int)(43.0f * base));
                if (n2 > 0.66f) {
                    c = add_color(c, color_rgb(28, 68, 35), 0.7f);
                } else if (n2 < 0.22f) {
                    c = color_rgb(35, 38, 34);
                }
                if (px == 2 || py == 2) c = add_color(c, color_rgb(57, 74, 50), 0.4f);
                if (px == 31 || py == 31) c = shade(c, 0.72f);
            }
            tex_set(t, x, y, c);
        }
    }

    for (int i = 0; i < 90; ++i) {
        int x = (int)(tex_noise(i, 40, 93) * 64.0f);
        int y = (int)(tex_noise(i, 41, 94) * 64.0f);
        int r = 1 + (int)(tex_noise(i, 42, 95) * 4.0f);
        uint32_t c = color_rgb(46 + r * 4, 86 + r * 5, 49 + r * 2);
        tex_disc(t, x, y, (float)r, c);
    }

    tex_rect(t, 0, 0, 63, 0, color_rgb(21, 26, 20));
}

static void gen_floor_metal(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 32;
            int py = y % 32;
            bool seam = px < 2 || py < 2;
            float n = tex_noise(x, y, 101);
            float brush = sinf((float)y * 0.83f + (float)px * 0.1f) * 0.5f + 0.5f;
            uint32_t c;
            if (seam) {
                c = color_rgb(17, 25, 27);
            } else {
                float base = 0.64f + brush * 0.12f + n * 0.15f;
                c = color_rgb((int)(39.0f * base), (int)(55.0f * base),
                              (int)(56.0f * base));
                if (px == 2 || py == 2) c = shade(c, 1.19f);
                if (px == 31 || py == 31) c = shade(c, 0.66f);
                if (py >= 14 && py <= 17) c = color_rgb(21, 31, 33);
            }
            tex_set(t, x, y, c);
        }
    }

    /* Grate bars and bolt highlights. */
    for (int px = 4; px < 64; px += 32) {
        for (int y = 13; y <= 18; ++y) {
            tex_hline(t, px, px + 24, y, y == 16 ? color_rgb(8, 13, 15)
                                                 : color_rgb(24, 38, 39));
        }
        tex_disc(t, px + 4, 5, 1.4f, color_rgb(102, 134, 132));
        tex_disc(t, px + 27, 5, 1.4f, color_rgb(102, 134, 132));
        tex_disc(t, px + 4, 27, 1.4f, color_rgb(79, 105, 104));
        tex_disc(t, px + 27, 27, 1.4f, color_rgb(79, 105, 104));
    }

    for (int x = 0; x < 64; x += 32) {
        tex_vline(t, x + 16, 24, 31, color_rgb(20, 92, 91));
        tex_vline(t, x + 17, 24, 31, color_rgb(11, 42, 43));
    }

    for (int i = 0; i < 56; ++i) {
        int x = (int)(tex_noise(i, 50, 102) * 64.0f);
        int y = (int)(tex_noise(i, 51, 103) * 64.0f);
        if (tex_noise(i, 52, 104) > 0.72f) tex_set(t, x, y, color_rgb(91, 124, 121));
    }
}

static void gen_floor_wood(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int plank = y / 16;
            int py = y % 16;
            bool seam = py < 1;
            float n = tex_noise(x, y, 111);
            float n2 = tex_noise(x / 4, y, 112);
            float grain = sinf((float)x * 0.21f + n * 8.0f + (float)plank * 1.7f);
            grain = grain * 0.5f + 0.5f;
            uint32_t c;
            if (seam) {
                c = color_rgb(25, 17, 12);
            } else {
                float base = 0.67f + grain * 0.16f + n * 0.13f;
                c = color_rgb((int)(79.0f * base), (int)(52.0f * base),
                              (int)(31.0f * base));
                if (py == 1) c = shade(c, 1.12f);
                if (py == 15) c = shade(c, 0.72f);
                if (n2 > 0.91f) c = color_rgb(98, 69, 40);
                if (n2 < 0.07f) c = color_rgb(42, 28, 18);
            }
            tex_set(t, x, y, c);
        }
    }

    /* Nail heads and plank ends. */
    for (int y = 8; y < 64; y += 16) {
        for (int x = 8; x < 64; x += 24) {
            tex_disc(t, x, y, 1.1f, color_rgb(29, 29, 27));
            tex_set(t, x - 1, y - 1, color_rgb(109, 100, 77));
        }
    }

    for (int x = 24; x < 64; x += 32) {
        tex_vline(t, x, 0, 63, color_rgb(32, 23, 15));
        tex_vline(t, x + 1, 0, 63, color_rgb(67, 46, 27));
    }
}

static void gen_floor_water(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            float fx = (float)x / 64.0f;
            float fy = (float)y / 64.0f;

            /* Integer frequencies keep the texture seamless at its edges. */
            float wave_a = sinf(fx * VC_TAU * 3.0f +
                                0.75f * sinf(fy * VC_TAU * 2.0f));
            float wave_b = cosf(fy * VC_TAU * 4.0f -
                                0.55f * sinf(fx * VC_TAU * 3.0f));
            float wave = clamp01(wave_a * 0.34f + wave_b * 0.34f + 0.5f);
            float low = tex_noise(x / 5, y / 5, 121);
            float depth = 0.28f + wave * 0.38f + low * 0.12f;

            int r = (int)(4.0f + depth * 12.0f);
            int g = (int)(15.0f + depth * 38.0f);
            int b = (int)(27.0f + depth * 51.0f);
            uint32_t c = color_rgb(r, g, b);

            /* A second interference pattern makes a sparse network of
               cold caustic veins rather than high-frequency static. */
            float caustic = sinf(fx * VC_TAU * 5.0f +
                                 sinf(fy * VC_TAU * 3.0f) * 1.8f) *
                            cosf(fy * VC_TAU * 4.0f +
                                 cosf(fx * VC_TAU * 2.0f) * 1.4f);
            if (caustic > 0.70f) {
                c = color_rgb((int)(18.0f + wave * 19.0f),
                              (int)(57.0f + wave * 38.0f),
                              (int)(65.0f + wave * 40.0f));
            }
            if (caustic > 0.93f && low > 0.42f) {
                c = color_rgb(83, 153, 151);
            }
            tex_set(t, x, y, c);
        }
    }

    /* A few hard glints catch the portal and brazier light. */
    for (int i = 0; i < 18; ++i) {
        int x = (int)(tex_noise(i, 65, 123) * 64.0f);
        int y = (int)(tex_noise(i, 66, 124) * 64.0f);
        if (tex_noise(i, 67, 125) > 0.45f) {
            tex_set(t, x, y, color_rgb(122, 190, 181));
            tex_set(t, (x + 1) % 64, y, color_rgb(48, 102, 105));
        }
    }
}

static void gen_ceiling_stone(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 32;
            int py = y % 32;
            bool seam = px < 1 || py < 1;
            float n = tex_noise(x, y, 131);
            float n2 = tex_noise(x / 3, y / 3, 132);
            uint32_t c;
            if (seam) {
                c = color_rgb(14, 17, 23);
            } else {
                float base = 0.67f + n * 0.22f;
                c = color_rgb((int)(36.0f * base), (int)(39.0f * base),
                              (int)(47.0f * base));
                if (px == 1 || py == 1) c = shade(c, 1.09f);
                if (n2 > 0.91f) c = color_rgb(54, 58, 68);
                if (n2 < 0.08f) c = color_rgb(20, 23, 29);
            }
            tex_set(t, x, y, c);
        }
    }
    for (int i = 0; i < 70; ++i) {
        int x = (int)(tex_noise(i, 70, 133) * 64.0f);
        int y = (int)(tex_noise(i, 71, 134) * 64.0f);
        if (tex_noise(i, 72, 135) > 0.7f) tex_set(t, x, y, color_rgb(20, 23, 29));
    }
}

static void gen_ceiling_moss(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            float n = tex_noise(x, y, 141);
            float n2 = tex_noise(x / 3, y / 3, 142);
            float base = 0.65f + n * 0.24f;
            uint32_t c = color_rgb((int)(27.0f * base), (int)(35.0f * base),
                                   (int)(27.0f * base));
            if (n2 > 0.76f) c = add_color(c, color_rgb(17, 48, 23), 0.65f);
            if (n2 < 0.12f) c = color_rgb(17, 23, 18);
            if (y % 16 == 0) c = color_rgb(15, 20, 16);
            tex_set(t, x, y, c);
        }
    }
    for (int i = 0; i < 80; ++i) {
        int x = (int)(tex_noise(i, 80, 143) * 64.0f);
        int y = (int)(tex_noise(i, 81, 144) * 64.0f);
        tex_set(t, x, y, color_rgb(45, 77, 41));
    }
}

static void gen_ceiling_metal(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int px = x % 16;
            int py = y % 16;
            float n = tex_noise(x, y, 151);
            uint32_t c;
            if (px < 1 || py < 1) {
                c = color_rgb(13, 19, 21);
            } else {
                float base = 0.62f + n * 0.22f;
                c = color_rgb((int)(31.0f * base), (int)(43.0f * base),
                              (int)(44.0f * base));
                if (px == 1 || py == 1) c = shade(c, 1.12f);
                if ((x / 16 + y / 16) % 3 == 0 && y % 16 > 8) {
                    c = add_color(c, color_rgb(12, 45, 49), 0.5f);
                }
            }
            tex_set(t, x, y, c);
        }
    }
    for (int y = 4; y < 64; y += 16) {
        for (int x = 4; x < 64; x += 16) {
            tex_disc(t, x, y, 1.0f, color_rgb(77, 99, 97));
        }
    }
}

static void gen_ceiling_wood(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            int py = y % 16;
            float n = tex_noise(x, y, 161);
            float grain = sinf((float)x * 0.23f + n * 9.0f);
            grain = grain * 0.5f + 0.5f;
            float base = 0.55f + grain * 0.18f + n * 0.12f;
            uint32_t c = color_rgb((int)(55.0f * base), (int)(37.0f * base),
                                   (int)(22.0f * base));
            if (py < 1) c = color_rgb(19, 13, 8);
            if (py == 1) c = shade(c, 1.16f);
            if (py > 13) c = shade(c, 0.7f);
            tex_set(t, x, y, c);
        }
    }
    for (int x = 7; x < 64; x += 32) {
        tex_vline(t, x, 0, 63, color_rgb(30, 21, 13));
        tex_vline(t, x + 1, 0, 63, color_rgb(70, 49, 27));
    }
}

static void gen_ceiling_void(Texture *t)
{
    tex_init(t);
    for (int y = 0; y < TEX_SIZE; ++y) {
        for (int x = 0; x < TEX_SIZE; ++x) {
            float fx = (float)x / 64.0f;
            float fy = (float)y / 64.0f;
            float nebula = sinf(fx * 7.0f + fy * 3.0f) * 0.5f + 0.5f;
            nebula *= sinf(fx * 2.0f - fy * 5.0f) * 0.5f + 0.5f;
            float n = tex_noise(x, y, 171);
            int r = (int)(5.0f + nebula * 12.0f + n * 3.0f);
            int g = (int)(7.0f + nebula * 9.0f + n * 4.0f);
            int b = (int)(15.0f + nebula * 22.0f + n * 7.0f);
            tex_set(t, x, y, color_rgb(r, g, b));
        }
    }
    for (int i = 0; i < 90; ++i) {
        int x = (int)(tex_noise(i, 90, 172) * 64.0f);
        int y = (int)(tex_noise(i, 91, 173) * 64.0f);
        uint32_t h = tex_hash(i, 92, 174);
        if ((h & 7u) == 0) {
            uint32_t c = (h & 8u) ? color_rgb(166, 201, 222)
                                  : color_rgb(117, 139, 197);
            tex_set(t, x, y, c);
            if ((h & 31u) == 0) {
                tex_set(t, x - 1, y, color_rgb(60, 78, 110));
                tex_set(t, x + 1, y, color_rgb(60, 78, 110));
                tex_set(t, x, y - 1, color_rgb(60, 78, 110));
                tex_set(t, x, y + 1, color_rgb(60, 78, 110));
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Sprites                                                            */
/* ------------------------------------------------------------------ */

static void draw_brazier_base(Texture *t)
{
    /* Feet. */
    for (int i = -1; i <= 1; ++i) {
        int cx = 32 + i * 10;
        tex_rect(t, cx - 2, 58, cx + 2, 63, color_rgb(35, 28, 23));
        tex_hline(t, cx - 2, cx + 2, 58, color_rgb(114, 91, 55));
    }

    /* Stem. */
    for (int y = 51; y < 61; ++y) {
        int half = 3 + (61 - y) / 4;
        for (int x = 32 - half; x <= 32 + half; ++x) {
            float n = tex_noise(x, y, 182);
            uint32_t c = color_rgb(52 + (int)(n * 25.0f),
                                   40 + (int)(n * 17.0f),
                                   28 + (int)(n * 10.0f));
            if (x < 32 - half / 2) c = shade(c, 1.2f);
            if (x > 32 + half / 2) c = shade(c, 0.66f);
            tex_set(t, x, y, c);
        }
    }

    /* Bowl, built row by row so it reads as a curved silhouette. */
    for (int y = 42; y <= 53; ++y) {
        float k = (float)(y - 42) / 11.0f;
        int half = 14 - (int)(k * 7.0f);
        for (int x = 32 - half; x <= 32 + half; ++x) {
            float nx = (float)(x - 32) / (float)half;
            float shade_k = 0.65f + 0.5f * (1.0f - fabsf(nx));
            uint32_t c = color_rgb((int)(68.0f * shade_k),
                                   (int)(50.0f * shade_k),
                                   (int)(34.0f * shade_k));
            if (y == 42) c = color_rgb(177, 126, 67);
            if (y == 43) c = color_rgb(108, 78, 47);
            if (y >= 50) c = shade(c, 0.7f);
            tex_set(t, x, y, c);
        }
    }

    /* Decorative band rivets. */
    for (int x = 20; x <= 44; x += 6) {
        tex_set(t, x, 47, color_rgb(181, 135, 76));
        tex_set(t, x, 48, color_rgb(71, 49, 31));
    }
}

static void gen_brazier_frame(Texture *t, int frame)
{
    tex_init(t);
    float phase = (float)frame * 0.7f;

    /* Layered halo.  These pixels have low alpha so the wall remains
       visible underneath the flame. */
    tex_glow(t, 32, 27, 30.0f, color_rgb(255, 113, 42), 34);
    tex_glow(t, 32, 28, 18.0f, color_rgb(255, 181, 73), 58);
    tex_glow(t, 32, 31, 9.0f, color_rgb(255, 241, 174), 94);

    /* Flame. */
    for (int y = 8; y <= 43; ++y) {
        float h = (float)(y - 8) / 35.0f;
        float half = 2.0f + h * 10.0f;
        float sway = sinf(h * 7.0f + phase) * 4.0f * (1.0f - h);
        if (y > 34) half *= 0.72f;
        int x0 = (int)(32.0f + sway - half);
        int x1 = (int)(32.0f + sway + half);
        for (int x = x0; x <= x1; ++x) {
            float dx = ((float)x - (32.0f + sway)) / maxf(half, 1.0f);
            float edge = 1.0f - fabsf(dx);
            if (edge <= 0.0f) continue;
            float n = tex_noise(x, y, 183 + frame);
            float core = clamp01((1.0f - h) * 0.85f + edge * 0.35f - 0.18f + n * 0.16f);
            uint32_t c;
            if (core > 0.73f) c = color_rgb(255, 244, 185);
            else if (core > 0.48f) c = color_rgb(255, 183, 67);
            else if (core > 0.26f) c = color_rgb(229, 103, 35);
            else c = color_rgb(147, 46, 22);
            int alpha = (int)(edge * 225.0f + 30.0f);
            if (alpha > 255) alpha = 255;
            tex_blend(t, x, y, color_rgba(color_r(c), color_g(c), color_b(c), alpha));
        }
    }

    /* Hot embers rising above the bowl. */
    for (int i = 0; i < 9; ++i) {
        float t1 = tex_noise(i, 184, frame + 1);
        float t2 = tex_noise(i, 185, frame + 1);
        int x = 24 + (int)(t1 * 17.0f);
        int y = 8 + (int)(t2 * 28.0f);
        tex_blend(t, x, y, color_rgba(255, 198, 104, 130));
    }

    draw_brazier_base(t);
}

static void gen_shard_frame(Texture *t, int frame)
{
    tex_init(t);
    float phase = (float)frame * 0.9f;
    tex_glow(t, 32, 32, 30.0f, color_rgb(30, 220, 217), 46);
    tex_glow(t, 32, 32, 16.0f, color_rgb(121, 255, 236), 76);

    /* Crystal silhouette. */
    for (int y = 13; y <= 53; ++y) {
        float cy = (float)y - 32.0f;
        float norm = cy < 0.0f ? -cy / 19.0f : cy / 21.0f;
        int half = (int)((1.0f - norm) * 13.0f + 2.0f);
        half += (int)(sinf(cy * 0.5f + phase) * 0.9f);
        if (half < 1) continue;
        for (int x = 32 - half; x <= 32 + half; ++x) {
            float nx = (float)(x - 32) / (float)half;
            float facet = 0.5f + 0.5f * sinf(nx * 5.0f + cy * 0.35f + phase);
            float core = clamp01(1.0f - fabsf(nx) * 1.15f - fabsf(cy) / 45.0f);
            uint32_t c;
            if (core > 0.62f) c = color_rgb(234, 255, 247);
            else if (facet > 0.64f) c = color_rgb(93, 255, 233);
            else if (facet > 0.30f) c = color_rgb(34, 189, 189);
            else c = color_rgb(17, 91, 113);
            if (x == 32) c = color_rgb(198, 255, 241);
            if (y == 32 && abs(x - 32) < 4) c = color_rgb(255, 255, 239);
            tex_set(t, x, y, c | 0xff000000u);
        }
    }

    /* Facet lines. */
    for (int i = 0; i < 3; ++i) {
        int x0 = 32 - 8 + i * 8;
        for (int y = 18; y < 48; ++y) {
            int x = x0 + (y - 18) / 9;
            if (tex_noise(x, y, 195 + frame) > 0.70f) {
                tex_blend(t, x, y, color_rgba(189, 255, 242, 165));
            }
        }
    }

    /* Orbiting sparks. */
    for (int i = 0; i < 10; ++i) {
        float a = (float)i / 10.0f * VC_TAU + phase;
        int x = 32 + (int)(cosf(a) * (18.0f + 4.0f * sinf(a * 2.0f)));
        int y = 32 + (int)(sinf(a) * (16.0f + 3.0f * cosf(a * 3.0f)));
        tex_blend(t, x, y, color_rgba(122, 255, 233, 120));
    }

    tex_set(t, 32, 32, color_rgba(255, 255, 245, 255));
}

static void gen_portal_frame(Texture *t, int frame)
{
    tex_init(t);
    float phase = (float)frame * VC_PI * 0.5f;
    float cx = 32.0f;
    float cy = 32.0f;

    /* Soft outer halo. */
    tex_glow(t, 32, 32, 32.0f, color_rgb(90, 54, 212), 36);
    tex_glow(t, 32, 32, 25.0f, color_rgb(31, 205, 202), 42);

    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float dx = (float)x - cx;
            float dy = (float)y - cy;
            float r = sqrtf(dx * dx + dy * dy) / 28.0f;
            float ang = atan2f(dy, dx);
            float n = tex_noise(x, y, 202 + frame * 7);

            if (r >= 0.82f && r <= 1.06f) {
                float ring = 1.0f - fabsf(r - 0.94f) / 0.12f;
                float pulse = 0.65f + 0.35f * sinf(ang * 7.0f - phase * 2.0f + r * 8.0f);
                int a = (int)(clamp01(ring) * (110.0f + pulse * 120.0f));
                if (n > 0.82f) a += 35;
                if (a > 255) a = 255;
                if (a > 0) {
                    uint32_t c = color_rgb(112, 243, 231);
                    if (sinf(ang * 5.0f + phase) > 0.45f) c = color_rgb(235, 229, 255);
                    if (n > 0.90f) c = color_rgb(255, 198, 111);
                    tex_blend(t, x, y, color_rgba(color_r(c), color_g(c), color_b(c), a));
                }
            }

            if (r > 0.18f && r < 0.78f) {
                float spiral = sinf(ang * 3.0f + r * 17.0f - phase * 3.0f);
                float wisps = spiral * 0.5f + 0.5f;
                wisps *= (1.0f - r / 0.78f);
                int a = (int)(wisps * (42.0f + n * 60.0f));
                if (a > 2) {
                    uint32_t c = n > 0.7f ? color_rgb(187, 120, 255)
                                          : color_rgb(31, 169, 189);
                    tex_blend(t, x, y, color_rgba(color_r(c), color_g(c), color_b(c), a));
                }
            }

            if (r > 1.06f && r < 1.36f) {
                int a = (int)((1.0f - (r - 1.06f) / 0.30f) * 34.0f);
                if (a > 0) {
                    tex_blend(t, x, y, color_rgba(99, 58, 218, a));
                }
            }
        }
    }

    /* Rune notches around the ring. */
    for (int i = 0; i < 8; ++i) {
        float a = (float)i / 8.0f * VC_TAU + phase * 0.15f;
        int x0 = 32 + (int)(cosf(a) * 26.0f);
        int y0 = 32 + (int)(sinf(a) * 26.0f);
        int x1 = 32 + (int)(cosf(a) * 30.0f);
        int y1 = 32 + (int)(sinf(a) * 30.0f);
        int steps = 6;
        for (int s = 0; s <= steps; ++s) {
            int x = x0 + (x1 - x0) * s / steps;
            int y = y0 + (y1 - y0) * s / steps;
            tex_blend(t, x, y, color_rgba(255, 218, 137, 190));
        }
    }

    /* A dark inner keyhole gives the portal a readable core. */
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float dx = (float)x - cx;
            float dy = (float)y - cy;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < 4.0f) {
                tex_blend(t, x, y, color_rgba(246, 255, 241, (int)((4.0f - d) * 45.0f)));
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public API                                                         */
/* ------------------------------------------------------------------ */

void textures_init(uint32_t seed)
{
    g_seed = seed ? seed : 1u;
    g_textures.seed = g_seed;

    gen_stone_wall(&g_textures.walls[WALL_STONE]);
    gen_brick_wall(&g_textures.walls[WALL_BRICK]);
    gen_metal_wall(&g_textures.walls[WALL_METAL]);
    gen_neon_wall(&g_textures.walls[WALL_NEON]);
    gen_wood_wall(&g_textures.walls[WALL_WOOD]);
    gen_door_wall(&g_textures.walls[WALL_DOOR]);

    gen_floor_stone(&g_textures.floors[FLOOR_STONE]);
    gen_floor_moss(&g_textures.floors[FLOOR_MOSS]);
    gen_floor_metal(&g_textures.floors[FLOOR_METAL]);
    gen_floor_wood(&g_textures.floors[FLOOR_WOOD]);
    gen_floor_water(&g_textures.floors[FLOOR_WATER]);

    gen_ceiling_stone(&g_textures.ceilings[CEIL_STONE]);
    gen_ceiling_moss(&g_textures.ceilings[CEIL_MOSS]);
    gen_ceiling_metal(&g_textures.ceilings[CEIL_METAL]);
    gen_ceiling_wood(&g_textures.ceilings[CEIL_WOOD]);
    gen_ceiling_void(&g_textures.ceilings[CEIL_VOID]);

    for (int f = 0; f < SPRITE_FRAMES; ++f) {
        gen_brazier_frame(&g_textures.sprites[SPRITE_BRAZIER][f], f);
        gen_shard_frame(&g_textures.sprites[SPRITE_SHARD][f], f);
        gen_portal_frame(&g_textures.sprites[SPRITE_PORTAL][f], f);
    }
}

void textures_free(void)
{
    memset(&g_textures, 0, sizeof(g_textures));
}

uint32_t texture_sample_wrap(const Texture *tex, float u, float v)
{
    u -= floorf(u);
    v -= floorf(v);
    int x = (int)(u * (float)tex->width);
    int y = (int)(v * (float)tex->height);
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= tex->width) x = tex->width - 1;
    if (y >= tex->height) y = tex->height - 1;
    return tex->pixels[y * tex->width + x];
}

uint32_t texture_sample_clamp(const Texture *tex, float u, float v)
{
    if (u <= 0.0f) u = 0.0f;
    if (v <= 0.0f) v = 0.0f;
    if (u >= 1.0f) u = 0.999999f;
    if (v >= 1.0f) v = 0.999999f;
    int x = (int)(u * (float)tex->width);
    int y = (int)(v * (float)tex->height);
    return tex->pixels[y * tex->width + x];
}

/* ==========================================================================
 * src/world.c
 * ========================================================================== */

/*
 * VOIDCASTER - the Umbral Reliquary.
 *
 * The map is authored as ASCII so the level can be edited without a tool.
 * Walls are solid cells; doors live in otherwise open cells and are tested
 * as thin sliding planes by the renderer.
 */


/*
 * #  stone       B  brick       M  metal       N  neon rune wall
 * W  wood        +  door        .  stone floor ,  moss floor
 * :  metal floor '  wood floor  ~  shallow water
 * T  brazier     *  shard       P  portal      S  start
 *
 * The outer rock is deliberately thick; it gives the rooms a sense of being
 * carved out of a larger, unseen structure.
 */
static const char *const MAP_ROWS[WORLD_H] = {
    "################################################",
    "##################NNNNNNNNNNNN##################",
    "##################N..........N##################",
    "##WWWWWWWWW#######N..T....T..N##################",
    "##W'''''''W#######N..~~~~~~..N##################",
    "##W'T'''''W#######N..~~P~~~..N##################",
    "##W'''''''W#######N..~~~~~~..N##################",
    "##W''''*''W#######N..~~~~~~..N##################",
    "##W'''''T'W#######N..T....T..N##################",
    "##W'''''''W#######NNNNN+NNNNNN##################",
    "##WWWW+WWWW############.########################",
    "######.################.########################",
    "##BBBB.BBBB############.#############MMMMMMMMM##",
    "##B,,,,,,,B#####................#####M:::::::M##",
    "##B,T,,,,,B#####.....T....T.....#####M:T:::::M##",
    "##B,,,,,,,B#####................#####M:::::::M##",
    "##B,,,,,,,B#####....#......#....#####M:::::::M##",
    "##B,,,,,,,+..........................+:::::::M##",
    "##B,,,*,,,B#####................#####M:::*:::M##",
    "##B,,,,,T,B#####....#......#....#####M:::::T:M##",
    "##B,,,,,,,B#####.....T....T.....#####M:::::::M##",
    "##BBBBBBBBB#####................#####MMMMMMMMM##",
    "#######################+########################",
    "###################...T.T....###################",
    "###################..........###################",
    "###################....S.....###################",
    "###################..........###################",
    "################################################"
};

static uint8_t wall_from_char(char c)
{
    switch (c) {
    case '#': return (uint8_t)(WALL_STONE + 1);
    case 'B': return (uint8_t)(WALL_BRICK + 1);
    case 'M': return (uint8_t)(WALL_METAL + 1);
    case 'N': return (uint8_t)(WALL_NEON + 1);
    case 'W': return (uint8_t)(WALL_WOOD + 1);
    default: return 0;
    }
}

static bool is_wall_char(char c)
{
    return c == '#' || c == 'B' || c == 'M' || c == 'N' || c == 'W';
}

static bool is_floor_char(char c)
{
    return c == '.' || c == ',' || c == ':' || c == '\'' || c == '~';
}

static void set_floor_theme(World *world, int x, int y, char c)
{
    FloorTexture floor_tex = FLOOR_STONE;
    CeilingTexture ceil_tex = CEIL_STONE;

    switch (c) {
    case ',': floor_tex = FLOOR_MOSS;  ceil_tex = CEIL_MOSS;  break;
    case ':': floor_tex = FLOOR_METAL; ceil_tex = CEIL_METAL; break;
    case '\'': floor_tex = FLOOR_WOOD; ceil_tex = CEIL_WOOD;  break;
    case '~': floor_tex = FLOOR_WATER; ceil_tex = CEIL_VOID;  break;
    default: break;
    }

    world->floors[y][x] = (uint8_t)floor_tex;
    world->ceilings[y][x] = (uint8_t)ceil_tex;
}

static uint8_t ceiling_for_floor(uint8_t floor_tex)
{
    switch (floor_tex) {
    case FLOOR_MOSS: return (uint8_t)CEIL_MOSS;
    case FLOOR_METAL: return (uint8_t)CEIL_METAL;
    case FLOOR_WOOD: return (uint8_t)CEIL_WOOD;
    case FLOOR_WATER: return (uint8_t)CEIL_VOID;
    default: return (uint8_t)CEIL_STONE;
    }
}

static int16_t add_door(World *world, int x, int y)
{
    if (world->door_count >= MAX_DOORS) return -1;
    int index = world->door_count++;
    Door *door = &world->doors[index];
    door->x = x;
    door->y = y;
    door->vertical = false;
    door->openness = 0.0f;
    door->target = 0.0f;
    door->moving = false;
    world->door_ids[y][x] = (int16_t)index;
    return (int16_t)index;
}

static int add_sprite(World *world, SpriteKind kind, float x, float y,
                      float z, float width, float height)
{
    if (world->sprite_count >= MAX_SPRITES) return -1;
    int index = world->sprite_count++;
    Sprite *sprite = &world->sprites[index];
    memset(sprite, 0, sizeof(*sprite));
    sprite->kind = kind;
    sprite->x = x;
    sprite->y = y;
    sprite->z = z;
    sprite->width = width;
    sprite->height = height;
    sprite->active = true;
    sprite->collected = false;
    sprite->phase = hash2_float((int)(x * 31.0f), (int)(y * 47.0f),
                                world->seed ^ 0xa53c9e1du) * VC_TAU;
    sprite->light_index = -1;
    return index;
}

static int add_light(World *world, float x, float y,
                     float r, float g, float b,
                     float intensity, float radius,
                     float phase, float flicker_speed, bool flicker)
{
    if (world->light_count >= MAX_LIGHTS) return -1;
    int index = world->light_count++;
    Light *light = &world->lights[index];
    light->x = x;
    light->y = y;
    light->r = r;
    light->g = g;
    light->b = b;
    light->intensity = intensity;
    light->radius = radius;
    light->phase = phase;
    light->flicker_speed = flicker_speed;
    light->active = true;
    light->flicker = flicker;
    return index;
}

static void infer_special_theme(World *world, int x, int y,
                                uint8_t special[WORLD_H][WORLD_W])
{
    int votes[FLOOR_COUNT];
    for (int i = 0; i < FLOOR_COUNT; ++i) votes[i] = 0;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            int nx = x + dx;
            int ny = y + dy;
            if (nx < 0 || ny < 0 || nx >= WORLD_W || ny >= WORLD_H) continue;
            if (special[ny][nx]) continue;
            if (world->walls[ny][nx] != 0) continue;
            if (world->door_ids[ny][nx] >= 0) continue;
            uint8_t ft = world->floors[ny][nx];
            if (ft >= FLOOR_COUNT) continue;
            votes[ft] += (dx == 0 || dy == 0) ? 2 : 1;
        }
    }

    int best = FLOOR_STONE;
    int best_votes = 0;
    for (int i = 0; i < FLOOR_COUNT; ++i) {
        if (votes[i] > best_votes) {
            best_votes = votes[i];
            best = i;
        }
    }

    world->floors[y][x] = (uint8_t)best;
    world->ceilings[y][x] = ceiling_for_floor((uint8_t)best);
}

bool world_init(World *world, uint32_t seed)
{
    memset(world, 0, sizeof(*world));
    world->seed = seed;
    world->start = vec_make(23.5f, 25.5f);
    world->start_angle = -VC_PI * 0.5f;
    world->portal_sprite = -1;
    world->portal_light = -1;
    world->time = 0.0;

    for (int y = 0; y < WORLD_H; ++y) {
        for (int x = 0; x < WORLD_W; ++x) {
            world->door_ids[y][x] = -1;
            world->floors[y][x] = (uint8_t)FLOOR_STONE;
            world->ceilings[y][x] = (uint8_t)CEIL_STONE;
        }
    }

    uint8_t special[WORLD_H][WORLD_W];
    memset(special, 0, sizeof(special));

    bool found_start = false;
    bool found_portal = false;
    int shard_count = 0;

    for (int y = 0; y < WORLD_H; ++y) {
        const char *row = MAP_ROWS[y];
        if ((int)strlen(row) != WORLD_W) {
            fprintf(stderr, "voidcaster: map row %d has width %zu, expected %d\n",
                    y, strlen(row), WORLD_W);
            return false;
        }

        for (int x = 0; x < WORLD_W; ++x) {
            char c = row[x];
            world->floors[y][x] = (uint8_t)FLOOR_STONE;
            world->ceilings[y][x] = (uint8_t)CEIL_STONE;

            if (is_wall_char(c)) {
                world->walls[y][x] = wall_from_char(c);
                continue;
            }

            if (is_floor_char(c)) {
                set_floor_theme(world, x, y, c);
                continue;
            }

            if (c == '+') {
                special[y][x] = 1;
                if (add_door(world, x, y) < 0) {
                    fprintf(stderr, "voidcaster: too many doors\n");
                    return false;
                }
                set_floor_theme(world, x, y, '.');
                continue;
            }

            if (c == 'S') {
                found_start = true;
                world->start = vec_make((float)x + 0.5f, (float)y + 0.5f);
                set_floor_theme(world, x, y, '.');
                continue;
            }

            if (c == 'T') {
                special[y][x] = 1;
                int sprite = add_sprite(world, SPRITE_BRAZIER,
                                        (float)x + 0.5f, (float)y + 0.5f,
                                        0.0f, 0.82f, 0.96f);
                if (sprite < 0) return false;
                float phase = world->sprites[sprite].phase;
                int light = add_light(world,
                                      (float)x + 0.5f, (float)y + 0.5f,
                                      1.0f, 0.68f, 0.42f,
                                      1.90f, 4.9f, phase, 8.0f, true);
                if (light < 0) return false;
                world->sprites[sprite].light_index = light;
                continue;
            }

            if (c == '*') {
                special[y][x] = 1;
                int sprite = add_sprite(world, SPRITE_SHARD,
                                        (float)x + 0.5f, (float)y + 0.5f,
                                        0.38f, 0.46f, 0.50f);
                if (sprite < 0) return false;
                float phase = world->sprites[sprite].phase;
                int light = add_light(world,
                                      (float)x + 0.5f, (float)y + 0.5f,
                                      0.20f, 0.94f, 0.88f,
                                      0.80f, 2.8f, phase, 3.2f, true);
                if (light < 0) return false;
                world->sprites[sprite].light_index = light;
                shard_count++;
                continue;
            }

            if (c == 'P') {
                special[y][x] = 1;
                world->portal_sprite = add_sprite(world, SPRITE_PORTAL,
                                                  (float)x + 0.5f, (float)y + 0.5f,
                                                  0.01f, 1.0f, 0.98f);
                if (world->portal_sprite < 0) return false;
                found_portal = true;
                float phase = world->sprites[world->portal_sprite].phase;
                world->portal_light = add_light(world,
                                                (float)x + 0.5f, (float)y + 0.5f,
                                                0.31f, 0.64f, 0.96f,
                                                0.58f, 6.2f, phase, 1.8f, true);
                if (world->portal_light < 0) return false;
                continue;
            }

            fprintf(stderr, "voidcaster: unknown map character '%c' at %d,%d\n",
                    c, x, y);
            return false;
        }
    }

    /* Cells occupied by doors and sprites inherit the surrounding room's
       material so thresholds and pillars do not create visual holes. */
    for (int y = 0; y < WORLD_H; ++y) {
        for (int x = 0; x < WORLD_W; ++x) {
            if (special[y][x]) infer_special_theme(world, x, y, special);
        }
    }

    /* Work out which way each door faces from its surrounding walls. */
    for (int i = 0; i < world->door_count; ++i) {
        Door *door = &world->doors[i];
        bool up = world_is_wall(world, door->x, door->y - 1);
        bool down = world_is_wall(world, door->x, door->y + 1);
        bool left = world_is_wall(world, door->x - 1, door->y);
        bool right = world_is_wall(world, door->x + 1, door->y);

        if (up && down && !(left && right)) {
            door->vertical = true;
        } else if (left && right && !(up && down)) {
            door->vertical = false;
        } else {
            door->vertical = (up || down) && !(left || right);
        }
    }

    if (!found_start || !found_portal || shard_count != 3) {
        fprintf(stderr, "voidcaster: invalid level (start=%d portal=%d shards=%d)\n",
                found_start ? 1 : 0, found_portal ? 1 : 0, shard_count);
        return false;
    }

    /* Validate that all objectives can be reached.  Closed doors count as
       passable here because the player can open them.  This catches most
       mistakes made while editing the ASCII map. */
    int start_x = (int)floorf(world->start.x);
    int start_y = (int)floorf(world->start.y);
    if (world->walls[start_y][start_x] != 0) {
        fprintf(stderr, "voidcaster: player start is inside a wall\n");
        return false;
    }

    bool seen[WORLD_H][WORLD_W];
    memset(seen, 0, sizeof(seen));
    int queue_x[WORLD_W * WORLD_H];
    int queue_y[WORLD_W * WORLD_H];
    int head = 0;
    int tail = 0;
    queue_x[tail] = start_x;
    queue_y[tail] = start_y;
    tail++;
    seen[start_y][start_x] = true;

    static const int dirs[4][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }
    };

    while (head < tail) {
        int cx = queue_x[head];
        int cy = queue_y[head];
        head++;
        for (int d = 0; d < 4; ++d) {
            int nx = cx + dirs[d][0];
            int ny = cy + dirs[d][1];
            if (nx < 0 || ny < 0 || nx >= WORLD_W || ny >= WORLD_H) continue;
            if (seen[ny][nx]) continue;
            if (world->walls[ny][nx] != 0) continue;
            seen[ny][nx] = true;
            queue_x[tail] = nx;
            queue_y[tail] = ny;
            tail++;
        }
    }

    for (int i = 0; i < world->sprite_count; ++i) {
        const Sprite *sprite = &world->sprites[i];
        if (sprite->kind != SPRITE_SHARD && sprite->kind != SPRITE_PORTAL) {
            continue;
        }
        int sx = (int)floorf(sprite->x);
        int sy = (int)floorf(sprite->y);
        if (sx < 0 || sy < 0 || sx >= WORLD_W || sy >= WORLD_H ||
            !seen[sy][sx]) {
            fprintf(stderr,
                    "voidcaster: %s at %d,%d is not reachable from the start\n",
                    sprite->kind == SPRITE_SHARD ? "shard" : "portal", sx, sy);
            return false;
        }
    }

    return true;
}

static bool raw_wall(const World *world, int x, int y)
{
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return true;
    return world->walls[y][x] != 0;
}

bool world_is_wall(const World *world, int x, int y)
{
    return raw_wall(world, x, y);
}

bool world_is_door_cell(const World *world, int x, int y)
{
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return false;
    return world->door_ids[y][x] >= 0;
}

bool world_is_solid(const World *world, int x, int y)
{
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) return true;
    if (world->walls[y][x] != 0) return true;

    int16_t id = world->door_ids[y][x];
    if (id >= 0) {
        const Door *door = &world->doors[id];
        if (door->openness < 0.90f) return true;
    }
    return false;
}

bool world_can_stand(const World *world, float x, float y, float radius)
{
    if (x - radius < 0.0f || y - radius < 0.0f ||
        x + radius > (float)WORLD_W || y + radius > (float)WORLD_H) {
        return false;
    }

    int x0 = (int)floorf(x - radius);
    int x1 = (int)floorf(x + radius);
    int y0 = (int)floorf(y - radius);
    int y1 = (int)floorf(y + radius);
    float r2 = radius * radius;

    for (int ty = y0; ty <= y1; ++ty) {
        for (int tx = x0; tx <= x1; ++tx) {
            if (!world_is_solid(world, tx, ty)) continue;

            float nearest_x = clampf(x, (float)tx, (float)tx + 1.0f);
            float nearest_y = clampf(y, (float)ty, (float)ty + 1.0f);
            float dx = x - nearest_x;
            float dy = y - nearest_y;
            if (dx * dx + dy * dy < r2) return false;
        }
    }
    return true;
}

uint8_t world_floor_texture(const World *world, int x, int y)
{
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) {
        return (uint8_t)FLOOR_STONE;
    }
    uint8_t tex = world->floors[y][x];
    return tex < FLOOR_COUNT ? tex : (uint8_t)FLOOR_STONE;
}

uint8_t world_ceiling_texture(const World *world, int x, int y)
{
    if (x < 0 || y < 0 || x >= WORLD_W || y >= WORLD_H) {
        return (uint8_t)CEIL_STONE;
    }
    uint8_t tex = world->ceilings[y][x];
    return tex < CEIL_COUNT ? tex : (uint8_t)CEIL_STONE;
}

bool world_is_water(const World *world, float x, float y)
{
    int tx = (int)floorf(x);
    int ty = (int)floorf(y);
    return world_floor_texture(world, tx, ty) == FLOOR_WATER;
}

void world_update(World *world, float dt)
{
    world->time += (double)dt;

    const float speed = 1.45f;
    for (int i = 0; i < world->door_count; ++i) {
        Door *door = &world->doors[i];
        if (door->openness < door->target) {
            door->openness += speed * dt;
            if (door->openness > door->target) door->openness = door->target;
            door->moving = true;
        } else if (door->openness > door->target) {
            door->openness -= speed * dt;
            if (door->openness < door->target) door->openness = door->target;
            door->moving = true;
        } else {
            door->moving = false;
        }
        door->openness = clamp01(door->openness);
    }
}

int world_find_door_near(const World *world, Vec2 position, float angle,
                         float max_distance)
{
    float fx = cosf(angle);
    float fy = sinf(angle);
    int best = -1;
    float best_dist = max_distance;

    for (int i = 0; i < world->door_count; ++i) {
        const Door *door = &world->doors[i];
        float dx = (float)door->x + 0.5f - position.x;
        float dy = (float)door->y + 0.5f - position.y;
        float d2 = dx * dx + dy * dy;
        if (d2 > max_distance * max_distance) continue;
        float d = sqrtf(d2);
        if (d < 0.0001f) continue;
        float dot = (dx * fx + dy * fy) / d;
        if (dot < 0.60f) continue;
        if (d < best_dist) {
            best_dist = d;
            best = i;
        }
    }
    return best;
}

int world_toggle_door(World *world, int door_index)
{
    if (door_index < 0 || door_index >= world->door_count) return -1;
    Door *door = &world->doors[door_index];
    door->target = door->target > 0.5f ? 0.0f : 1.0f;
    door->moving = true;
    return door->target > 0.5f ? 1 : 0;
}

bool world_try_collect_shard(World *world, Vec2 position)
{
    for (int i = 0; i < world->sprite_count; ++i) {
        Sprite *sprite = &world->sprites[i];
        if (sprite->kind != SPRITE_SHARD || !sprite->active) continue;
        float dx = sprite->x - position.x;
        float dy = sprite->y - position.y;
        if (dx * dx + dy * dy > 0.55f * 0.55f) continue;

        sprite->active = false;
        sprite->collected = true;
        if (sprite->light_index >= 0 &&
            sprite->light_index < world->light_count) {
            world->lights[sprite->light_index].active = false;
        }
        return true;
    }
    return false;
}

void world_set_portal_awake(World *world, bool awake)
{
    world->portal_awake = awake;
    if (world->portal_light >= 0 && world->portal_light < world->light_count) {
        Light *light = &world->lights[world->portal_light];
        light->active = true;
        light->intensity = awake ? 1.85f : 0.58f;
        light->radius = awake ? 7.8f : 6.2f;
        light->r = awake ? 0.39f : 0.31f;
        light->g = awake ? 0.87f : 0.64f;
        light->b = 1.0f;
    }
}

bool world_portal_reached(const World *world, Vec2 position)
{
    if (world->portal_sprite < 0 ||
        world->portal_sprite >= world->sprite_count) {
        return false;
    }
    const Sprite *portal = &world->sprites[world->portal_sprite];
    float dx = portal->x - position.x;
    float dy = portal->y - position.y;
    return dx * dx + dy * dy < 0.72f * 0.72f;
}

int world_remaining_shards(const World *world)
{
    int count = 0;
    for (int i = 0; i < world->sprite_count; ++i) {
        if (world->sprites[i].kind == SPRITE_SHARD &&
            world->sprites[i].active) {
            count++;
        }
    }
    return count;
}

/* ==========================================================================
 * src/render.c
 * ========================================================================== */

/*
 * VOIDCASTER - a from-scratch terminal raycaster renderer.
 *
 * Rendering order:
 *   1. perspective-projected ceiling and floor
 *   2. DDA walls and thin sliding door planes (writing a depth buffer)
 *   3. alpha-blended billboard sprites (depth tested against walls)
 *   4. vignette / scanline / film-grain grade
 *   5. minimap and crosshair as crisp overlays
 */


#define MAX_RAY_STEPS 256
#define MAX_SPRITE_DRAW 64

typedef struct {
    Vec2 position;
    Vec2 dir;
    Vec2 plane;
    float tan_half;
    float projection;
    float horizon;
    float eye_height;
    int width;
    int height;
} Camera;

typedef struct {
    bool found;
    float distance;
    float world_x;
    float world_y;
    float u;
    int side;
    int texture;
} RayHit;

typedef struct {
    int sprite_index;
    float depth;
    float side;
} SpriteRef;

/* ------------------------------------------------------------------ */
/* Canvas                                                             */
/* ------------------------------------------------------------------ */

bool canvas_init(Canvas *canvas, int width, int height)
{
    memset(canvas, 0, sizeof(*canvas));
    return canvas_resize(canvas, width, height);
}

bool canvas_resize(Canvas *canvas, int width, int height)
{
    if (width < 1) width = 1;
    if (height < 1) height = 1;
    if (canvas->width == width && canvas->height == height &&
        canvas->pixels != NULL && canvas->depth != NULL) {
        return true;
    }

    size_t count = (size_t)width * (size_t)height;
    if (count > (SIZE_MAX / sizeof(uint32_t)) ||
        count > (SIZE_MAX / sizeof(float))) {
        return false;
    }

    /* Allocate both buffers before releasing the old ones so a failed
       resize leaves the existing canvas intact and consistent. */
    uint32_t *pixels = malloc(count * sizeof(uint32_t));
    if (pixels == NULL) return false;

    float *depth = malloc(count * sizeof(float));
    if (depth == NULL) {
        free(pixels);
        return false;
    }

    free(canvas->pixels);
    free(canvas->depth);
    canvas->pixels = pixels;
    canvas->depth = depth;
    canvas->width = width;
    canvas->height = height;
    return true;
}

void canvas_free(Canvas *canvas)
{
    free(canvas->pixels);
    free(canvas->depth);
    canvas->pixels = NULL;
    canvas->depth = NULL;
    canvas->width = 0;
    canvas->height = 0;
}

void canvas_clear(Canvas *canvas, uint32_t color)
{
    size_t count = (size_t)canvas->width * (size_t)canvas->height;
    for (size_t i = 0; i < count; ++i) {
        canvas->pixels[i] = color;
    }
}

static void blend_pixel(Canvas *canvas, int x, int y, uint32_t color, int alpha)
{
    if (x < 0 || y < 0 || x >= canvas->width || y >= canvas->height) return;
    if (alpha <= 0) return;
    if (alpha > 255) alpha = 255;

    uint32_t *dstp = &canvas->pixels[y * canvas->width + x];
    uint32_t dst = *dstp;
    int inv = 255 - alpha;
    int r = (color_r(color) * alpha + color_r(dst) * inv) / 255;
    int g = (color_g(color) * alpha + color_g(dst) * inv) / 255;
    int b = (color_b(color) * alpha + color_b(dst) * inv) / 255;
    *dstp = color_rgb(r, g, b);
}

static void blend_rect(Canvas *canvas, int x0, int y0, int w, int h,
                       uint32_t color, int alpha)
{
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            blend_pixel(canvas, x, y, color, alpha);
        }
    }
}

static void draw_line(Canvas *canvas, int x0, int y0, int x1, int y1,
                      uint32_t color, int alpha)
{
    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        blend_pixel(canvas, x0, y0, color, alpha);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Lighting                                                           */
/* ------------------------------------------------------------------ */

static void sample_light(const World *world, Vec2 player, float wx, float wy,
                         double time, float *out_r, float *out_g, float *out_b)
{
    float lr = 0.170f;
    float lg = 0.190f;
    float lb = 0.260f;

    /* A small personal aura keeps near geometry legible without flattening
       the dungeon's pools of darkness. */
    float pdx = wx - player.x;
    float pdy = wy - player.y;
    float aura = 0.115f / (1.0f + (pdx * pdx + pdy * pdy) * 1.4f);
    lr += aura * 0.80f;
    lg += aura * 0.92f;
    lb += aura * 1.15f;

    for (int i = 0; i < world->light_count; ++i) {
        const Light *light = &world->lights[i];
        if (!light->active) continue;

        float dx = wx - light->x;
        float dy = wy - light->y;
        float d2 = dx * dx + dy * dy;
        float r2 = light->radius * light->radius;
        if (d2 >= r2) continue;

        float att = 1.0f - d2 / r2;
        att *= att;
        float flicker = 1.0f;
        if (light->flicker) {
            double t = time * (double)light->flicker_speed + (double)light->phase;
            flicker = 0.86f + 0.09f * sinf((float)t) +
                      0.05f * sinf((float)t * 2.37f + 1.7f);
        }
        float power = att * light->intensity * flicker;
        lr += light->r * power;
        lg += light->g * power;
        lb += light->b * power;
    }

    *out_r = lr;
    *out_g = lg;
    *out_b = lb;
}

static uint32_t shade_texture(uint32_t texel, float lr, float lg, float lb,
                              float dist, float vertical)
{
    float fog = 1.0f - expf(-dist * 0.045f);
    if (fog > 0.92f) fog = 0.92f;

    float r = (float)color_r(texel) * lr;
    float g = (float)color_g(texel) * lg;
    float b = (float)color_b(texel) * lb;

    r *= vertical;
    g *= vertical;
    b *= vertical;

    const float fog_r = 5.0f;
    const float fog_g = 7.0f;
    const float fog_b = 14.0f;
    r = r * (1.0f - fog) + fog_r * fog;
    g = g * (1.0f - fog) + fog_g * fog;
    b = b * (1.0f - fog) + fog_b * fog;

    if (r > 255.0f) r = 255.0f;
    if (g > 255.0f) g = 255.0f;
    if (b > 255.0f) b = 255.0f;
    if (r < 0.0f) r = 0.0f;
    if (g < 0.0f) g = 0.0f;
    if (b < 0.0f) b = 0.0f;

    return color_rgb((int)r, (int)g, (int)b);
}

/* ------------------------------------------------------------------ */
/* Ceilings and floors                                                */
/* ------------------------------------------------------------------ */

static void render_planes(Canvas *canvas, const World *world,
                          const RenderView *view, const Camera *cam)
{
    float eye = cam->eye_height;
    float ceil_height = 1.0f;
    int width = canvas->width;
    int height = canvas->height;
    float water_time = (float)view->time;

    for (int y = 0; y < height; ++y) {
        float dy = (float)y + 0.5f - cam->horizon;
        bool is_floor = dy > 0.0f;
        if (fabsf(dy) < 0.001f) {
            for (int x = 0; x < width; ++x) {
                canvas->pixels[y * width + x] = color_rgb(5, 7, 14);
            }
            continue;
        }

        float plane_height = is_floor ? eye : (ceil_height - eye);
        float row_dist = plane_height * cam->projection / fabsf(dy);
        if (row_dist > 90.0f) {
            for (int x = 0; x < width; ++x) {
                canvas->pixels[y * width + x] = color_rgb(5, 7, 14);
            }
            continue;
        }

        for (int x = 0; x < width; ++x) {
            float camera_x = 2.0f * ((float)x + 0.5f) / (float)width - 1.0f;
            float rx = cam->dir.x + cam->plane.x * camera_x;
            float ry = cam->dir.y + cam->plane.y * camera_x;

            float wx = cam->position.x + rx * row_dist;
            float wy = cam->position.y + ry * row_dist;
            int tx = (int)floorf(wx);
            int ty = (int)floorf(wy);
            float u = fractf(wx);
            float v = fractf(wy);

            uint8_t tex_id;
            const Texture *tex;
            if (is_floor) {
                tex_id = world_floor_texture(world, tx, ty);
                tex = &g_textures.floors[tex_id];

                if (tex_id == FLOOR_WATER) {
                    float wobble = 0.015f * sinf(water_time * 1.7f + wy * 5.0f);
                    float ripple = 0.011f * cosf(water_time * 1.2f + wx * 4.0f);
                    u = fractf(u + wobble);
                    v = fractf(v + ripple);
                }
            } else {
                tex_id = world_ceiling_texture(world, tx, ty);
                tex = &g_textures.ceilings[tex_id];
            }

            uint32_t texel = texture_sample_wrap(tex, u, v);
            float dist = row_dist * sqrtf(rx * rx + ry * ry);
            float lr, lg, lb;
            sample_light(world, cam->position, wx, wy, view->time, &lr, &lg, &lb);

            if (!is_floor) {
                lr *= 0.72f;
                lg *= 0.74f;
                lb *= 0.78f;
            }

            float vertical = is_floor ? 1.0f : 0.87f;
            uint32_t color = shade_texture(texel, lr, lg, lb, dist, vertical);
            canvas->pixels[y * width + x] = color;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Walls                                                              */
/* ------------------------------------------------------------------ */

static bool door_ray_hit(const Door *door, Vec2 origin, Vec2 ray, RayHit *hit)
{
    if (door->openness >= 0.985f) return false;

    bool vertical = door->vertical;
    float denom = vertical ? ray.x : ray.y;
    if (fabsf(denom) < 0.000001f) return false;

    float plane_coord = vertical ? (float)door->x + 0.5f
                                 : (float)door->y + 0.5f;
    float origin_coord = vertical ? origin.x : origin.y;
    float t = (plane_coord - origin_coord) / denom;
    if (t <= 0.0001f) return false;

    float hit_x = origin.x + ray.x * t;
    float hit_y = origin.y + ray.y * t;
    float local = vertical ? (hit_y - (float)door->y)
                           : (hit_x - (float)door->x);
    if (local < 0.0f || local > 1.0f) return false;

    const float slab_width = 0.94f;
    const float slab_inset = 0.03f;
    float shift = door->openness * slab_width;
    float a = slab_inset + shift;
    float b = slab_inset + slab_width + shift;
    if (local < a || local > b) return false;

    float u = (local - a) / slab_width;
    u = clamp01(u);
    if ((vertical && ray.x > 0.0f) || (!vertical && ray.y < 0.0f)) {
        u = 1.0f - u;
    }

    hit->found = true;
    hit->distance = t;
    hit->world_x = hit_x;
    hit->world_y = hit_y;
    hit->u = u;
    hit->side = vertical ? 0 : 1;
    hit->texture = WALL_DOOR;
    return true;
}

static bool cast_ray(const World *world, Vec2 origin, Vec2 ray, RayHit *hit)
{
    memset(hit, 0, sizeof(*hit));

    int map_x = (int)floorf(origin.x);
    int map_y = (int)floorf(origin.y);
    if (map_x < 0 || map_y < 0 || map_x >= WORLD_W || map_y >= WORLD_H) {
        return false;
    }

    int step_x = ray.x < 0.0f ? -1 : 1;
    int step_y = ray.y < 0.0f ? -1 : 1;

    float delta_x = fabsf(ray.x) < 0.0000001f ? 1.0e30f : fabsf(1.0f / ray.x);
    float delta_y = fabsf(ray.y) < 0.0000001f ? 1.0e30f : fabsf(1.0f / ray.y);

    float side_x = ray.x < 0.0f ? (origin.x - (float)map_x) * delta_x
                                : ((float)map_x + 1.0f - origin.x) * delta_x;
    float side_y = ray.y < 0.0f ? (origin.y - (float)map_y) * delta_y
                                : ((float)map_y + 1.0f - origin.y) * delta_y;

    int side = 0;

    for (int step = 0; step < MAX_RAY_STEPS; ++step) {
        if (map_x < 0 || map_y < 0 || map_x >= WORLD_W || map_y >= WORLD_H) {
            break;
        }

        int16_t door_id = world->door_ids[map_y][map_x];
        if (door_id >= 0) {
            const Door *door = &world->doors[door_id];
            if (door_ray_hit(door, origin, ray, hit)) {
                return true;
            }
        }

        uint8_t wall = world->walls[map_y][map_x];
        if (wall != 0) {
            float t;
            if (step == 0) {
                t = 0.0001f;
            } else if (side == 0) {
                t = side_x - delta_x;
            } else {
                t = side_y - delta_y;
            }
            if (t < 0.0001f) t = 0.0001f;

            float hit_x = origin.x + ray.x * t;
            float hit_y = origin.y + ray.y * t;
            float wall_coord = side == 0 ? hit_y : hit_x;
            float u = fractf(wall_coord);
            if ((side == 0 && ray.x > 0.0f) ||
                (side == 1 && ray.y < 0.0f)) {
                u = 1.0f - u;
            }

            hit->found = true;
            hit->distance = t;
            hit->world_x = hit_x;
            hit->world_y = hit_y;
            hit->u = clamp01(u);
            hit->side = side;
            hit->texture = (int)wall - 1;
            return true;
        }

        if (side_x < side_y) {
            side_x += delta_x;
            map_x += step_x;
            side = 0;
        } else {
            side_y += delta_y;
            map_y += step_y;
            side = 1;
        }
    }

    return false;
}

static void render_walls(Canvas *canvas, const World *world,
                         const RenderView *view, const Camera *cam)
{
    int width = canvas->width;
    int height = canvas->height;

    for (int x = 0; x < width; ++x) {
        float camera_x = 2.0f * ((float)x + 0.5f) / (float)width - 1.0f;
        Vec2 ray = vec_make(cam->dir.x + cam->plane.x * camera_x,
                            cam->dir.y + cam->plane.y * camera_x);

        RayHit hit;
        if (!cast_ray(world, cam->position, ray, &hit)) continue;

        float depth = maxf(hit.distance, 0.0001f);
        float line_height = cam->projection / depth;
        float top = cam->horizon - (1.0f - cam->eye_height) * line_height;
        float bottom = cam->horizon + cam->eye_height * line_height;
        if (bottom < 0.0f || top >= (float)height) continue;

        int y0 = (int)floorf(top);
        int y1 = (int)ceilf(bottom) - 1;
        if (y0 < 0) y0 = 0;
        if (y1 >= height) y1 = height - 1;
        if (y1 < y0) continue;

        int texture_id = hit.texture;
        if (texture_id < 0 || texture_id >= WALL_COUNT) texture_id = WALL_STONE;
        const Texture *tex = &g_textures.walls[texture_id];

        float lr, lg, lb;
        sample_light(world, cam->position, hit.world_x, hit.world_y,
                     view->time, &lr, &lg, &lb);

        if (hit.side == 1) {
            lr *= 0.73f;
            lg *= 0.74f;
            lb *= 0.77f;
        }
        if (texture_id == WALL_NEON) {
            lr += 0.22f;
            lg += 0.48f;
            lb += 0.52f;
        } else if (texture_id == WALL_DOOR) {
            lr += 0.025f;
            lg += 0.035f;
            lb += 0.030f;
        }

        float inv_line = 1.0f / maxf(line_height, 0.0001f);
        float dist = depth * sqrtf(ray.x * ray.x + ray.y * ray.y);
        int pixel_base = y0 * width + x;

        for (int y = y0; y <= y1; ++y) {
            float v = ((float)y + 0.5f - top) * inv_line;
            v = clamp01(v);
            uint32_t texel = texture_sample_wrap(tex, hit.u, v);
            float vertical = 1.0f - v * 0.12f;
            uint32_t color = shade_texture(texel, lr, lg, lb, dist, vertical);
            canvas->pixels[pixel_base] = color;
            canvas->depth[pixel_base] = depth;
            pixel_base += width;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Sprites                                                            */
/* ------------------------------------------------------------------ */

static int sprite_frame(const Sprite *sprite, double time)
{
    float fps;
    switch (sprite->kind) {
    case SPRITE_BRAZIER: fps = 9.0f; break;
    case SPRITE_SHARD:   fps = 4.0f; break;
    case SPRITE_PORTAL:  fps = 6.0f; break;
    default:             fps = 1.0f; break;
    }
    int frame = (int)(time * (double)fps + (double)sprite->phase * 0.37);
    frame %= SPRITE_FRAMES;
    if (frame < 0) frame += SPRITE_FRAMES;
    return frame;
}

static void render_sprites(Canvas *canvas, const World *world,
                           const RenderView *view, const Camera *cam)
{
    int width = canvas->width;
    int height = canvas->height;
    SpriteRef refs[MAX_SPRITE_DRAW];
    int ref_count = 0;

    for (int i = 0; i < world->sprite_count && ref_count < MAX_SPRITE_DRAW; ++i) {
        const Sprite *sprite = &world->sprites[i];
        if (!sprite->active) continue;

        float rx = sprite->x - cam->position.x;
        float ry = sprite->y - cam->position.y;
        float forward = rx * cam->dir.x + ry * cam->dir.y;
        if (forward <= 0.04f) continue;
        float lateral = rx * (-cam->dir.y) + ry * cam->dir.x;
        refs[ref_count].sprite_index = i;
        refs[ref_count].depth = forward;
        refs[ref_count].side = lateral;
        ref_count++;
    }

    /* Painter's order, farthest first.  With transparent glows this matters. */
    for (int i = 1; i < ref_count; ++i) {
        SpriteRef key = refs[i];
        int j = i - 1;
        while (j >= 0 && refs[j].depth < key.depth) {
            refs[j + 1] = refs[j];
            j--;
        }
        refs[j + 1] = key;
    }

    for (int i = 0; i < ref_count; ++i) {
        int index = refs[i].sprite_index;
        const Sprite *sprite = &world->sprites[index];
        int frame = sprite_frame(sprite, view->time);
        const Texture *tex = &g_textures.sprites[sprite->kind][frame];

        float depth = refs[i].depth;
        float sx = (float)width * 0.5f + refs[i].side * cam->projection / depth;

        float z = sprite->z;
        if (sprite->kind == SPRITE_SHARD) {
            z += sinf((float)view->time * 1.6f + sprite->phase) * 0.07f;
        }

        float height_px = cam->projection * sprite->height / depth;
        float width_px = cam->projection * sprite->width / depth;
        if (height_px < 0.2f || width_px < 0.2f) continue;

        float bottom = cam->horizon + (cam->eye_height - z) * cam->projection / depth;
        float top = bottom - height_px;
        float left = sx - width_px * 0.5f;
        float right = left + width_px;

        int x0 = (int)floorf(left);
        int x1 = (int)ceilf(right) - 1;
        int y0 = (int)floorf(top);
        int y1 = (int)ceilf(bottom) - 1;
        if (x1 < 0 || x0 >= width || y1 < 0 || y0 >= height) continue;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= width) x1 = width - 1;
        if (y1 >= height) y1 = height - 1;

        /* Sprites live inside a one-unit-high room.  Clip their screen
           extents against the projected ceiling and floor planes; this also
           keeps tall glows from painting over the ceiling. */
        int ceiling_y = (int)floorf(cam->horizon -
                                    (1.0f - cam->eye_height) *
                                    cam->projection / depth);
        int floor_y = (int)ceilf(cam->horizon + cam->eye_height *
                                 cam->projection / depth) - 1;
        if (y0 < ceiling_y) y0 = ceiling_y;
        if (y1 > floor_y) y1 = floor_y;
        if (y1 < 0 || y0 >= height) continue;
        if (y0 < 0) y0 = 0;
        if (y1 >= height) y1 = height - 1;
        if (x1 < x0 || y1 < y0) continue;

        float relx = sprite->x - cam->position.x;
        float rely = sprite->y - cam->position.y;
        float fog_dist = sqrtf(relx * relx + rely * rely);
        float fog = 1.0f - expf(-fog_dist * 0.045f);
        if (fog > 0.92f) fog = 0.92f;

        bool portal = sprite->kind == SPRITE_PORTAL;
        float tint = 1.0f;
        if (portal) tint = view->portal_awake ? 1.10f : 0.55f;

        for (int y = y0; y <= y1; ++y) {
            float v = ((float)y + 0.5f - top) / height_px;
            if (v < 0.0f || v > 1.0f) continue;
            int row = y * width;
            for (int x = x0; x <= x1; ++x) {
                float u = ((float)x + 0.5f - left) / width_px;
                if (u < 0.0f || u > 1.0f) continue;
                int pixel_index = row + x;
                if (depth > canvas->depth[pixel_index] + 0.01f) continue;

                uint32_t texel = texture_sample_clamp(tex, u, v);
                int alpha = color_a(texel);
                if (alpha <= 0) continue;

                float r = (float)color_r(texel) * tint;
                float g = (float)color_g(texel) * tint;
                float b = (float)color_b(texel) * tint;
                r = r * (1.0f - fog) + 8.0f * fog;
                g = g * (1.0f - fog) + 9.0f * fog;
                b = b * (1.0f - fog) + 16.0f * fog;
                if (r > 255.0f) r = 255.0f;
                if (g > 255.0f) g = 255.0f;
                if (b > 255.0f) b = 255.0f;

                uint32_t src = color_rgb((int)r, (int)g, (int)b);
                uint32_t dst = canvas->pixels[pixel_index];
                int inv = 255 - alpha;
                int dr = (color_r(src) * alpha + color_r(dst) * inv) / 255;
                int dg = (color_g(src) * alpha + color_g(dst) * inv) / 255;
                int db = (color_b(src) * alpha + color_b(dst) * inv) / 255;
                canvas->pixels[pixel_index] = color_rgb(dr, dg, db);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Post processing, overlays                                          */
/* ------------------------------------------------------------------ */

static void post_process(Canvas *canvas, double time, float flash)
{
    /* Wrap the timestamp before converting it to an integer.  The grain is
       cosmetic, and this keeps very long sessions or large --time values
       from overflowing the conversion. */
    double stamp = time * 1000.0;
    if (!isfinite(stamp)) stamp = 0.0;
    stamp = fmod(stamp, 4294967296.0);
    if (stamp < 0.0) stamp += 4294967296.0;
    uint32_t seed = (uint32_t)stamp * 0x9e3779b9u;
    int width = canvas->width;
    int height = canvas->height;

    for (int y = 0; y < height; ++y) {
        float ny = 2.0f * ((float)y + 0.5f) / (float)height - 1.0f;
        for (int x = 0; x < width; ++x) {
            float nx = 2.0f * ((float)x + 0.5f) / (float)width - 1.0f;
            float d2 = nx * nx * 0.60f + ny * ny * 0.90f;
            float vignette = 1.0f - d2 * 0.30f;
            if (vignette < 0.56f) vignette = 0.56f;

            int index = y * width + x;
            uint32_t c = canvas->pixels[index];
            float r = (float)color_r(c) * vignette;
            float g = (float)color_g(c) * vignette;
            float b = (float)color_b(c) * vignette;

            /* A barely perceptible interlace gives the image a phosphor feel
               without turning it into a striped mess. */
            if ((y & 1) == 0) {
                r *= 0.985f;
                g *= 0.985f;
                b *= 0.985f;
            }

            uint32_t grain_hash = hash2_u32(x, y, seed);
            int grain = (int)(grain_hash & 7u) - 3;
            if ((grain_hash & 31u) == 0u) grain *= 2;
            r += (float)grain;
            g += (float)grain;
            b += (float)grain;

            if (flash > 0.001f) {
                float f = flash;
                r += 145.0f * f;
                g += 175.0f * f;
                b += 190.0f * f;
            }

            if (r < 0.0f) r = 0.0f;
            if (g < 0.0f) g = 0.0f;
            if (b < 0.0f) b = 0.0f;
            if (r > 255.0f) r = 255.0f;
            if (g > 255.0f) g = 255.0f;
            if (b > 255.0f) b = 255.0f;
            canvas->pixels[index] = color_rgb((int)r, (int)g, (int)b);
        }
    }
}

static uint32_t minimap_wall_color(int texture)
{
    switch (texture) {
    case WALL_BRICK: return color_rgb(111, 62, 51);
    case WALL_METAL: return color_rgb(53, 103, 100);
    case WALL_NEON:  return color_rgb(30, 132, 128);
    case WALL_WOOD:  return color_rgb(92, 68, 40);
    case WALL_DOOR:  return color_rgb(211, 149, 70);
    default:         return color_rgb(68, 79, 96);
    }
}

static void draw_minimap_full(Canvas *canvas, const World *world,
                              const RenderView *view)
{
    int cw = canvas->width;
    int ch = canvas->height;
    if (cw < 64 || ch < 40) return;

    int scale = (cw >= 150 && ch >= 76) ? 2 : 1;
    int span_x = scale == 2 ? 25 : 23;
    int span_y = scale == 2 ? 17 : 15;
    int inner_w = span_x * scale;
    int inner_h = span_y * scale;
    int panel_w = inner_w + 6;
    int panel_h = inner_h + 6;
    if (panel_w > cw - 6 || panel_h > ch - 6) return;

    int panel_x = cw - panel_w - 3;
    int panel_y = 3;
    int inner_x = panel_x + 3;
    int inner_y = panel_y + 3;

    blend_rect(canvas, panel_x, panel_y, panel_w, panel_h,
               color_rgb(7, 10, 17), 218);
    blend_rect(canvas, panel_x, panel_y, panel_w, 1,
               color_rgb(75, 101, 113), 190);
    blend_rect(canvas, panel_x, panel_y + panel_h - 1, panel_w, 1,
               color_rgb(39, 57, 68), 180);
    blend_rect(canvas, panel_x, panel_y, 1, panel_h,
               color_rgb(50, 73, 84), 180);
    blend_rect(canvas, panel_x + panel_w - 1, panel_y, 1, panel_h,
               color_rgb(38, 53, 64), 180);

    int origin_x = (int)floorf(view->position.x) - span_x / 2;
    int origin_y = (int)floorf(view->position.y) - span_y / 2;

    for (int ty = 0; ty < span_y; ++ty) {
        for (int tx = 0; tx < span_x; ++tx) {
            int mx = origin_x + tx;
            int my = origin_y + ty;
            if (mx < 0 || my < 0 || mx >= WORLD_W || my >= WORLD_H) continue;

            int sx = inner_x + tx * scale;
            int sy = inner_y + ty * scale;
            uint32_t color = color_rgb(19, 25, 34);
            int alpha = 175;

            int16_t door_id = world->door_ids[my][mx];
            if (world->walls[my][mx] != 0) {
                color = minimap_wall_color((int)world->walls[my][mx] - 1);
                alpha = 225;
            } else if (door_id >= 0) {
                const Door *door = &world->doors[door_id];
                color = door->openness > 0.5f ? color_rgb(82, 187, 143)
                                             : color_rgb(212, 151, 70);
                alpha = 240;
            } else if (world->floors[my][mx] == FLOOR_WATER) {
                color = color_rgb(18, 49, 66);
                alpha = 150;
            } else if (world->floors[my][mx] == FLOOR_MOSS) {
                color = color_rgb(27, 39, 28);
            } else if (world->floors[my][mx] == FLOOR_METAL) {
                color = color_rgb(24, 36, 38);
            } else if (world->floors[my][mx] == FLOOR_WOOD) {
                color = color_rgb(35, 28, 21);
            }

            blend_rect(canvas, sx, sy, scale, scale, color, alpha);
        }
    }

    /* Sprite markers are deliberately brighter than the architecture. */
    for (int i = 0; i < world->sprite_count; ++i) {
        const Sprite *sprite = &world->sprites[i];
        if (!sprite->active) continue;
        int mx = (int)floorf(sprite->x);
        int my = (int)floorf(sprite->y);
        int tx = mx - origin_x;
        int ty = my - origin_y;
        if (tx < 0 || ty < 0 || tx >= span_x || ty >= span_y) continue;
        int sx = inner_x + tx * scale;
        int sy = inner_y + ty * scale;
        if (sprite->kind == SPRITE_SHARD) {
            int size = scale == 2 ? 3 : 2;
            blend_rect(canvas, sx, sy, size, size,
                       color_rgb(89, 255, 229), 255);
        } else if (sprite->kind == SPRITE_PORTAL) {
            int size = scale == 2 ? 4 : 3;
            uint32_t c = view->portal_awake ? color_rgb(196, 109, 255)
                                            : color_rgb(72, 58, 102);
            blend_rect(canvas, sx - 1, sy - 1, size, size, c, 245);
            blend_rect(canvas, sx, sy, size - 2, size - 2,
                       color_rgb(109, 239, 240), 220);
        }
    }

    float player_x = inner_x + (view->position.x - (float)origin_x) * (float)scale;
    float player_y = inner_y + (view->position.y - (float)origin_y) * (float)scale;
    int pxi = (int)player_x;
    int pyi = (int)player_y;
    int dir_x = (int)(cosf(view->angle) * (float)(scale * 5) +
                      (view->angle > 0.0f ? 0.5f : -0.5f));
    int dir_y = (int)(sinf(view->angle) * (float)(scale * 5) +
                      (view->angle > 0.0f ? 0.5f : -0.5f));
    draw_line(canvas, pxi, pyi, pxi + dir_x, pyi + dir_y,
              color_rgb(249, 222, 157), 190);
    blend_rect(canvas, pxi - 1, pyi - 1, 2, 2,
               color_rgb(255, 242, 196), 255);
    blend_rect(canvas, pxi, pyi, 1, 1, color_rgb(255, 255, 255), 255);
}

static void draw_crosshair_overlay(Canvas *canvas, float bob)
{
    int cx = canvas->width / 2;
    int cy = canvas->height / 2 + (int)lroundf(bob * 0.55f);
    int gap = canvas->width > 140 ? 3 : 2;
    int len = canvas->width > 140 ? 4 : 3;

    for (int i = gap; i < gap + len; ++i) {
        blend_pixel(canvas, cx - i, cy, color_rgb(9, 15, 20), 120);
        blend_pixel(canvas, cx + i, cy, color_rgb(9, 15, 20), 120);
        blend_pixel(canvas, cx, cy - i, color_rgb(9, 15, 20), 120);
        blend_pixel(canvas, cx, cy + i, color_rgb(9, 15, 20), 120);
    }
    for (int i = gap; i < gap + len - 1; ++i) {
        blend_pixel(canvas, cx - i, cy, color_rgb(206, 242, 231), 195);
        blend_pixel(canvas, cx + i, cy, color_rgb(206, 242, 231), 195);
        blend_pixel(canvas, cx, cy - i, color_rgb(206, 242, 231), 195);
        blend_pixel(canvas, cx, cy + i, color_rgb(206, 242, 231), 195);
    }
    blend_pixel(canvas, cx, cy, color_rgb(255, 232, 170), 255);
}

/* ------------------------------------------------------------------ */
/* Frame orchestration                                                */
/* ------------------------------------------------------------------ */

void render_scene(Canvas *canvas, const World *world, const RenderView *view)
{
    if (canvas == NULL || world == NULL || view == NULL) return;
    if (canvas->pixels == NULL || canvas->depth == NULL) return;

    size_t count = (size_t)canvas->width * (size_t)canvas->height;
    for (size_t i = 0; i < count; ++i) {
        canvas->depth[i] = 1.0e30f;
    }

    float fov = clampf(view->fov_degrees, 35.0f, 110.0f) * VC_PI / 180.0f;
    float tan_half = tanf(fov * 0.5f);
    if (tan_half < 0.01f) tan_half = 0.01f;

    Camera cam;
    cam.position = view->position;
    cam.dir = vec_make(cosf(view->angle), sinf(view->angle));
    cam.plane = vec_make(-cam.dir.y * tan_half, cam.dir.x * tan_half);
    cam.tan_half = tan_half;
    cam.projection = (float)canvas->width * 0.5f / tan_half;
    cam.horizon = (float)canvas->height * 0.5f + view->bob;
    cam.eye_height = view->eye_height;
    cam.width = canvas->width;
    cam.height = canvas->height;

    render_planes(canvas, world, view, &cam);
    render_walls(canvas, world, view, &cam);
    render_sprites(canvas, world, view, &cam);
    post_process(canvas, view->time, view->flash);

    if (view->draw_minimap) {
        draw_minimap_full(canvas, world, view);
    }
    if (view->draw_crosshair) {
        draw_crosshair_overlay(canvas, view->bob);
    }
}

bool canvas_write_ppm(const Canvas *canvas, const char *path)
{
    if (canvas == NULL || canvas->pixels == NULL || path == NULL) return false;

    FILE *fp;
    bool to_stdout = strcmp(path, "-") == 0;
    if (to_stdout) {
        fp = stdout;
    } else {
        fp = fopen(path, "wb");
        if (fp == NULL) {
            fprintf(stderr, "voidcaster: cannot open '%s' for writing\n", path);
            return false;
        }
    }

    if (fprintf(fp, "P6\n%d %d\n255\n", canvas->width, canvas->height) < 0) {
        if (!to_stdout) fclose(fp);
        return false;
    }

    size_t row_bytes = (size_t)canvas->width * 3u;
    uint8_t *row = malloc(row_bytes);
    if (row == NULL) {
        if (!to_stdout) fclose(fp);
        return false;
    }

    bool ok = true;
    for (int y = 0; y < canvas->height && ok; ++y) {
        for (int x = 0; x < canvas->width; ++x) {
            uint32_t c = canvas->pixels[y * canvas->width + x];
            row[x * 3 + 0] = (uint8_t)color_r(c);
            row[x * 3 + 1] = (uint8_t)color_g(c);
            row[x * 3 + 2] = (uint8_t)color_b(c);
        }
        if (fwrite(row, 1, row_bytes, fp) != row_bytes) ok = false;
    }

    free(row);
    if (!to_stdout && fclose(fp) != 0) ok = false;
    if (!ok) fprintf(stderr, "voidcaster: failed while writing PPM image\n");
    return ok;
}

/* ==========================================================================
 * src/terminal.c
 * ========================================================================== */

/*
 * VOIDCASTER - ANSI terminal backend.
 *
 * Each character cell encodes two vertical pixels with U+2580 (upper half
 * block): the upper pixel is the foreground colour and the lower pixel is
 * the background colour.  The renderer is therefore allowed to use square
 * pixels even though terminal cells are usually twice as tall as wide.
 */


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

/* ==========================================================================
 * src/main.c
 * ========================================================================== */

/*
 * VOIDCASTER - a terminal raycaster in C.
 *
 * Interactive game, headless PPM snapshots, and a renderer benchmark live
 * behind one executable.  There are no external assets or libraries.
 */


#define EYE_HEIGHT 0.52f
#define FRAME_CLAMP 0.05

typedef struct {
    bool snapshot_set;
    bool bench_set;
    const char *snapshot_path;
    int bench_frames;
    int width;
    int height;
    bool width_given;
    bool height_given;
    int fps_limit;
    float fov;
    uint32_t seed;
    ColorMode color;
    int map_mode; /* -1 auto, 0 off, 1 on */
    bool has_pos;
    Vec2 pos;
    bool has_angle;
    float angle_degrees;
    double time;
} Options;

typedef struct {
    World world;
    Canvas canvas;
    Vec2 position;
    float angle;
    float fov;
    float bob;
    float bob_phase;
    float bob_amp;
    float flash;
    bool minimap;
    bool paused;
    bool won;
    bool running;
    int shards;
    int doors_opened;
    bool door_touched[MAX_DOORS];
    double elapsed;
    double fps;
    double message_timer;
    char message[192];
    bool message_alert;
} Game;

static double main_now_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void sleep_seconds(double seconds)
{
    if (seconds <= 0.0) return;
    struct timespec req;
    req.tv_sec = (time_t)seconds;
    req.tv_nsec = (long)((seconds - (double)req.tv_sec) * 1000000000.0);
    if (req.tv_nsec < 0) req.tv_nsec = 0;
    while (nanosleep(&req, &req) != 0 && errno == EINTR) {
        /* Resume the remaining time. */
    }
}

static void set_message(Game *game, const char *text, double seconds, bool alert)
{
    snprintf(game->message, sizeof(game->message), "%s", text);
    game->message_timer = seconds;
    game->message_alert = alert;
}

static void update_fps(Game *game, double dt)
{
    if (dt <= 0.0001) return;
    double instant = 1.0 / dt;
    if (game->fps < 0.1) {
        game->fps = instant;
    } else {
        game->fps += (instant - game->fps) * 0.09;
    }
}

static void format_clock(char *buf, size_t size, double seconds)
{
    int total = (int)seconds;
    if (total < 0) total = 0;
    int mins = total / 60;
    int secs = total % 60;
    snprintf(buf, size, "%02d:%02d", mins, secs);
}

static bool game_start(Game *game, const Options *opt)
{
    memset(&game->world, 0, sizeof(game->world));
    if (!world_init(&game->world, opt->seed)) return false;

    game->position = game->world.start;
    game->angle = game->world.start_angle;
    if (opt->has_pos) game->position = opt->pos;
    if (opt->has_angle) game->angle = opt->angle_degrees * VC_PI / 180.0f;
    game->fov = opt->fov;
    game->bob = 0.0f;
    game->bob_phase = 0.0f;
    game->bob_amp = 0.0f;
    game->flash = 0.0f;
    game->paused = false;
    game->won = false;
    game->running = true;
    game->shards = 0;
    game->doors_opened = 0;
    memset(game->door_touched, 0, sizeof(game->door_touched));
    game->elapsed = 0.0;
    game->message_timer = 0.0;
    game->message_alert = false;
    set_message(game, "THREE SHARDS. ONE SEALED GATE.", 6.0, false);
    return true;
}

static void game_restart(Game *game, const Options *opt)
{
    bool keep_minimap = game->minimap;
    double keep_fps = game->fps;
    if (!game_start(game, opt)) {
        game->running = false;
        return;
    }
    game->minimap = keep_minimap;
    game->fps = keep_fps;
    set_message(game, "THE RELIQUARY REMEMBERS. AGAIN.", 3.0, false);
}

static void game_try_move(Game *game, float dx, float dy)
{
    float new_x = game->position.x + dx;
    if (world_can_stand(&game->world, new_x, game->position.y, PLAYER_RADIUS)) {
        game->position.x = new_x;
    }

    float new_y = game->position.y + dy;
    if (world_can_stand(&game->world, game->position.x, new_y, PLAYER_RADIUS)) {
        game->position.y = new_y;
    }
}

static void game_update(Game *game, const InputState *input, float dt)
{
    if (game->paused || game->won) return;

    int turn = (input->held[VCKEY_TURN_RIGHT] ? 1 : 0) -
               (input->held[VCKEY_TURN_LEFT] ? 1 : 0);
    if (turn != 0) {
        game->angle += (float)turn * 2.05f * dt;
        if (game->angle > VC_PI) game->angle -= VC_TAU;
        if (game->angle < -VC_PI) game->angle += VC_TAU;
    }

    float forward = (input->held[VCKEY_FORWARD] ? 1.0f : 0.0f) -
                    (input->held[VCKEY_BACK] ? 1.0f : 0.0f);
    float strafe = (input->held[VCKEY_STRAFE_RIGHT] ? 1.0f : 0.0f) -
                   (input->held[VCKEY_STRAFE_LEFT] ? 1.0f : 0.0f);

    float input_length = sqrtf(forward * forward + strafe * strafe);
    if (input_length > 1.0f) {
        forward /= input_length;
        strafe /= input_length;
        input_length = 1.0f;
    }

    float speed = 2.35f;
    if (input->held[VCKEY_SPRINT]) speed *= 1.65f;
    if (world_is_water(&game->world, game->position.x, game->position.y)) {
        speed *= 0.62f;
    }

    float fx = cosf(game->angle);
    float fy = sinf(game->angle);
    float rx = -fy;
    float ry = fx;

    if (input_length > 0.001f) {
        float dx = (fx * forward + rx * strafe) * speed * dt;
        float dy = (fy * forward + ry * strafe) * speed * dt;
        game_try_move(game, dx, dy);
        game->bob_phase += dt * (input->held[VCKEY_SPRINT] ? 12.5f : 9.2f);
    }

    float target_amp = input_length > 0.001f ? 1.0f : 0.0f;
    game->bob_amp += (target_amp - game->bob_amp) * minf(1.0f, dt * 8.5f);
    game->bob = sinf(game->bob_phase * 2.0f) * 1.18f * game->bob_amp;

    world_update(&game->world, dt);
    game->elapsed += (double)dt;

    if (world_try_collect_shard(&game->world, game->position)) {
        game->shards++;
        game->flash = 1.0f;
        if (game->shards == 1) {
            set_message(game, "SHARD RECOVERED. TWO REMAIN.", 4.2, false);
        } else if (game->shards == 2) {
            set_message(game, "SHARD RECOVERED. ONE REMAINS.", 4.2, false);
        } else {
            world_set_portal_awake(&game->world, true);
            set_message(game,
                        "THE THREE SHARDS RESONATE. THE NORTH GATE IS OPEN.",
                        6.0, true);
        }
    }

    if (!game->world.portal_awake && game->shards == 3) {
        world_set_portal_awake(&game->world, true);
    }

    if (game->world.portal_awake &&
        world_portal_reached(&game->world, game->position)) {
        game->won = true;
    }
}

static int nearest_door(const Game *game)
{
    return world_find_door_near(&game->world, game->position,
                                game->angle, 2.05f);
}

static bool near_portal(const Game *game, float radius)
{
    if (game->world.portal_sprite < 0 ||
        game->world.portal_sprite >= game->world.sprite_count) {
        return false;
    }
    const Sprite *portal = &game->world.sprites[game->world.portal_sprite];
    float dx = portal->x - game->position.x;
    float dy = portal->y - game->position.y;
    return dx * dx + dy * dy < radius * radius;
}

static void game_interact(Game *game)
{
    int door_index = nearest_door(game);
    if (door_index >= 0) {
        const Door *door = &game->world.doors[door_index];
        bool closing = door->target > 0.5f;
        int player_cell_x = (int)floorf(game->position.x);
        int player_cell_y = (int)floorf(game->position.y);
        if (closing && player_cell_x == door->x && player_cell_y == door->y) {
            set_message(game, "STEP CLEAR OF THE GATE FIRST.", 2.0, true);
            return;
        }
        int result = world_toggle_door(&game->world, door_index);

        if (result == 1) {
            if (!game->door_touched[door_index]) {
                game->door_touched[door_index] = true;
                game->doors_opened++;
            }
            set_message(game, "THE GATE GRINDS OPEN.", 2.0, false);
        } else if (result == 0) {
            set_message(game, closing ? "THE GATE SEALS SHUT."
                                      : "THE GATE GRINDS SHUT.", 2.0, false);
        }
        return;
    }

    if (near_portal(game, 2.1f)) {
        if (game->world.portal_awake) {
            set_message(game, "THE GATE WAITS FOR YOUR STEP.", 2.2, true);
        } else {
            set_message(game, "THE GATE IS SEALED. THREE SHARDS ARE REQUIRED.",
                        3.0, true);
        }
        return;
    }

    set_message(game, "ONLY THE DARK ANSWERS.", 1.6, false);
}

static void game_build_hud(const Game *game, Hud *hud, int door_index)
{
    memset(hud, 0, sizeof(*hud));
    snprintf(hud->title, sizeof(hud->title), "VOIDCASTER");

    if (game->paused) {
        snprintf(hud->status, sizeof(hud->status), "PAUSED");
        hud->alert = true;
    } else if (game->message_timer > 0.0 && game->message[0] != '\0') {
        snprintf(hud->status, sizeof(hud->status), "%s", game->message);
        hud->alert = game->message_alert;
    } else {
        char clock[16];
        format_clock(clock, sizeof(clock), game->elapsed);
        int fps = (int)(game->fps + 0.5);
        if (fps < 0) fps = 0;
        snprintf(hud->status, sizeof(hud->status),
                 "SHARDS %d/3   %s   %d FPS", game->shards, clock, fps);
        hud->alert = game->world.portal_awake;
    }

    if (game->paused) {
        snprintf(hud->hint, sizeof(hud->hint),
                 "P RESUME   R RESTART   Q/ESC QUIT");
    } else if (door_index >= 0) {
        const Door *door = &game->world.doors[door_index];
        snprintf(hud->hint, sizeof(hud->hint), "%s",
                 door->target > 0.5f ? "SPACE CLOSE GATE" : "SPACE OPEN GATE");
    } else if (near_portal(game, 2.6f)) {
        snprintf(hud->hint, sizeof(hud->hint), "%s",
                 game->world.portal_awake ? "ENTER THE GATE" : "GATE SEALED");
    } else {
        snprintf(hud->hint, sizeof(hud->hint),
                 "WASD MOVE   M MAP   H HELP");
    }
}

static void render_game(Game *game, const RenderView *view)
{
    render_scene(&game->canvas, &game->world, view);
}

static void build_view(const Game *game, RenderView *view)
{
    memset(view, 0, sizeof(*view));
    view->position = game->position;
    view->angle = game->angle;
    view->fov_degrees = game->fov;
    view->eye_height = EYE_HEIGHT;
    view->bob = game->bob;
    view->shards_collected = game->shards;
    view->portal_awake = game->world.portal_awake;
    view->draw_minimap = game->minimap;
    view->draw_crosshair = true;
    view->flash = game->flash;
    view->time = game->world.time;
}

static bool resize_canvas(Terminal *term, Game *game)
{
    int width = term->cols;
    int height = (term->rows - 1) * 2;
    if (height < 2) height = 2;
    return canvas_resize(&game->canvas, width, height);
}

static void show_session_summary(const Game *game)
{
    char clock[16];
    format_clock(clock, sizeof(clock), game->elapsed);
    printf("\n");
    printf("VOIDCASTER // session closed\n");
    printf("  shards %d/3   doors disturbed %d   time %s\n",
           game->shards, game->doors_opened, clock);
}

static int run_interactive(const Options *opt)
{
    textures_init(opt->seed);

    Terminal term;
    terminal_install_signals();
    if (!terminal_init(&term, opt->color)) return 1;

    if (term.cols < 60 || term.rows < 18) {
        terminal_shutdown(&term);
        fprintf(stderr, "voidcaster: terminal too small (%dx%d). "
                        "Use at least 60x18; 100x30 or larger is recommended.\n",
                term.cols, term.rows);
        return 1;
    }

    Game game;
    memset(&game, 0, sizeof(game));
    game.minimap = opt->map_mode < 0 ? (term.cols >= 120) : (opt->map_mode != 0);
    game.fps = 0.0;
    if (!game_start(&game, opt)) {
        terminal_shutdown(&term);
        fprintf(stderr, "voidcaster: could not build level\n");
        return 1;
    }

    int canvas_height = (term.rows - 1) * 2;
    if (canvas_height < 2) canvas_height = 2;
    if (!canvas_init(&game.canvas, term.cols, canvas_height)) {
        terminal_shutdown(&term);
        fprintf(stderr, "voidcaster: out of memory\n");
        return 1;
    }

    double frame_interval = 1.0 / (double)opt->fps_limit;
    double last_frame = main_now_seconds();
    double next_frame = last_frame;
    InputState input;
    memset(&input, 0, sizeof(input));

    for (;;) {
        game.running = true;
        memset(&input, 0, sizeof(input));

        while (!terminal_quit_requested() && !game.won && game.running) {
            double now = main_now_seconds();
            double real_dt = now - last_frame;
            if (real_dt < 0.0) real_dt = 0.0;
            if (real_dt > 0.2) real_dt = 0.2;
            last_frame = now;
            update_fps(&game, real_dt);
            if (game.message_timer > 0.0) {
                game.message_timer -= real_dt;
                if (game.message_timer < 0.0) game.message_timer = 0.0;
            }
            game.flash = maxf(0.0f, game.flash - (float)real_dt * 2.8f);

            if (terminal_take_resize()) {
                terminal_refresh_size(&term);
                if (!resize_canvas(&term, &game)) {
                    fprintf(stderr, "voidcaster: out of memory while resizing\n");
                    game.running = false;
                    break;
                }
            }

            terminal_poll(&term, &input, 0.0);

            if (input.pressed[VCKEY_QUIT]) break;
            if (input.pressed[VCKEY_HELP]) {
                terminal_show_help(&term);
                memset(&input, 0, sizeof(input));
                set_message(&game, "THE RELIQUARY WAITS.", 1.6, false);
                last_frame = main_now_seconds();
                next_frame = last_frame;
            }
            if (input.pressed[VCKEY_RESTART]) {
                game_restart(&game, opt);
                if (!game.running) break;
            }
            if (input.pressed[VCKEY_PAUSE]) {
                game.paused = !game.paused;
                if (game.paused) {
                    set_message(&game, "PAUSED. PRESS P TO RESUME.", 0.0, true);
                } else {
                    set_message(&game, "THE DARK RESUMES.", 1.2, false);
                }
            }
            if (input.pressed[VCKEY_MAP]) {
                game.minimap = !game.minimap;
            }

            float sim_dt = (float)minf((float)real_dt, FRAME_CLAMP);
            if (input.pressed[VCKEY_INTERACT] && !game.paused) {
                game_interact(&game);
            }

            if (!game.paused) {
                game_update(&game, &input, sim_dt);
            }

            if (game.won) break;

            int door_index = game.paused ? -1 : nearest_door(&game);
            Hud hud;
            game_build_hud(&game, &hud, door_index);
            RenderView view;
            build_view(&game, &view);
            render_game(&game, &view);
            terminal_present(&term, &game.canvas, &hud);

            now = main_now_seconds();
            next_frame += frame_interval;
            if (next_frame < now) next_frame = now;
            sleep_seconds(next_frame - now);
        }

        if (terminal_quit_requested() || !game.running) break;
        if (!game.won) break;

        bool restart = terminal_show_ending(&term, game.shards,
                                            game.doors_opened,
                                            game.elapsed);
        if (!restart) break;

        game_restart(&game, opt);
        if (!game.running) break;
        last_frame = main_now_seconds();
        next_frame = last_frame;
    }

    terminal_shutdown(&term);
    show_session_summary(&game);
    canvas_free(&game.canvas);
    return 0;
}

static int run_snapshot(const Options *opt)
{
    textures_init(opt->seed);

    World world;
    if (!world_init(&world, opt->seed)) {
        fprintf(stderr, "voidcaster: could not build level\n");
        return 1;
    }

    Canvas canvas;
    if (!canvas_init(&canvas, opt->width, opt->height)) {
        fprintf(stderr, "voidcaster: out of memory for %dx%d canvas\n",
                opt->width, opt->height);
        return 1;
    }

    Vec2 position = opt->has_pos ? opt->pos : world.start;
    float angle = opt->has_angle ? opt->angle_degrees * VC_PI / 180.0f
                                 : world.start_angle;

    RenderView view;
    memset(&view, 0, sizeof(view));
    view.position = position;
    view.angle = angle;
    view.fov_degrees = opt->fov;
    view.eye_height = EYE_HEIGHT;
    view.bob = 0.0f;
    view.shards_collected = 0;
    view.portal_awake = false;
    view.draw_minimap = opt->map_mode > 0;
    view.draw_crosshair = true;
    view.flash = 0.0f;
    view.time = opt->time;

    double start = main_now_seconds();
    render_scene(&canvas, &world, &view);
    double elapsed = main_now_seconds() - start;

    bool ok = canvas_write_ppm(&canvas, opt->snapshot_path);
    if (ok) {
        fprintf(stderr,
                "voidcaster: wrote %s (%dx%d, %.2f ms, seed %08x)\n",
                opt->snapshot_path, canvas.width, canvas.height,
                elapsed * 1000.0, opt->seed);
    }

    canvas_free(&canvas);
    return ok ? 0 : 1;
}

static int run_benchmark(const Options *opt)
{
    textures_init(opt->seed);

    World world;
    if (!world_init(&world, opt->seed)) {
        fprintf(stderr, "voidcaster: could not build level\n");
        return 1;
    }

    Canvas canvas;
    if (!canvas_init(&canvas, opt->width, opt->height)) {
        fprintf(stderr, "voidcaster: out of memory for %dx%d canvas\n",
                opt->width, opt->height);
        return 1;
    }

    RenderView view;
    memset(&view, 0, sizeof(view));
    view.position = opt->has_pos ? opt->pos : world.start;
    view.angle = opt->has_angle ? opt->angle_degrees * VC_PI / 180.0f
                                : world.start_angle;
    view.fov_degrees = opt->fov;
    view.eye_height = EYE_HEIGHT;
    view.bob = 0.0f;
    view.draw_minimap = opt->map_mode > 0;
    view.draw_crosshair = true;
    view.time = 0.0;

    /* Warm caches and catch obvious errors before timing. */
    render_scene(&canvas, &world, &view);

    uint64_t checksum = 0;
    int frames = opt->bench_frames;
    double start = main_now_seconds();
    for (int i = 0; i < frames; ++i) {
        view.time = (double)i / 60.0;
        render_scene(&canvas, &world, &view);
        size_t sample = (size_t)(i * 7919) %
                        ((size_t)canvas.width * (size_t)canvas.height);
        checksum += canvas.pixels[sample];
    }
    double elapsed = main_now_seconds() - start;

    double fps = elapsed > 0.0 ? (double)frames / elapsed : 0.0;
    printf("voidcaster benchmark\n");
    printf("  resolution : %dx%d\n", canvas.width, canvas.height);
    printf("  frames     : %d\n", frames);
    printf("  time       : %.3f s\n", elapsed);
    printf("  average    : %.2f ms/frame, %.1f fps\n",
           elapsed * 1000.0 / (double)frames, fps);
    printf("  checksum   : %016llx\n",
           (unsigned long long)checksum);

    canvas_free(&canvas);
    return 0;
}

static void print_usage(FILE *out, const char *argv0)
{
    fprintf(out,
            "VOIDCASTER - a software raycaster for the terminal\n"
            "\n"
            "Usage: %s [options]\n"
            "\n"
            "Interactive:\n"
            "  --fps N              frame cap, 10..240 (default 30)\n"
            "  --fov DEG            horizontal field of view, 40..100 (default 70)\n"
            "  --map / --no-map     start with minimap on/off\n"
            "  --color MODE         auto, truecolor, or 256\n"
            "  --seed N             texture/world seed (hex or decimal)\n"
            "\n"
            "Headless:\n"
            "  --snapshot FILE      render one frame to a PPM file ('-' = stdout)\n"
            "  --bench N            render N frames and report throughput\n"
            "  --width N            image width for snapshot/benchmark\n"
            "  --height N           image height for snapshot/benchmark\n"
            "  --pos X,Y            camera position for snapshot/benchmark\n"
            "  --angle DEG          camera angle (0=east, 90=south)\n"
            "  --time SECONDS       animation time for snapshot/benchmark\n"
            "\n"
            "  -h, --help           show this help\n"
            "  --version            show version\n"
            "\n"
            "Controls: WASD move/strafe, arrows turn, SHIFT sprint, SPACE use,\n"
            "          M map, P pause, H help, R restart, Q/ESC quit.\n"
            "Goal: recover three shards, then enter the northern gate.\n"
            "\n"
            "Snapshots need no terminal:\n"
            "  %s --snapshot voidcaster.ppm --width 960 --height 540\n",
            argv0, argv0);
}

static uint32_t parse_seed(const char *text)
{
    errno = 0;
    char *end = NULL;
    unsigned long value = strtoul(text, &end, 0);
    if (errno != 0 || end == text || *end != '\0' || value > 0xfffffffful) {
        fprintf(stderr, "voidcaster: invalid seed '%s'\n", text);
        exit(2);
    }
    return (uint32_t)value;
}

static bool parse_camera_position(const char *text, Vec2 *pos)
{
    float x = 0.0f;
    float y = 0.0f;
    char extra = 0;
    if (sscanf(text, " %f , %f %c", &x, &y, &extra) != 2) return false;
    if (!isfinite(x) || !isfinite(y)) return false;
    pos->x = x;
    pos->y = y;
    return true;
}

int main(int argc, char **argv)
{
    Options opt;
    memset(&opt, 0, sizeof(opt));
    opt.width = 480;
    opt.height = 270;
    opt.bench_frames = 120;
    opt.fps_limit = 30;
    opt.fov = 70.0f;
    opt.seed = 0x9c3e7a51u;
    opt.color = COLOR_AUTO;
    opt.map_mode = -1;
    opt.time = 0.8;

    static const struct option long_options[] = {
        { "snapshot", required_argument, NULL, 's' },
        { "bench",    required_argument, NULL, 'b' },
        { "width",    required_argument, NULL, 'w' },
        { "height",   required_argument, NULL, 'H' },
        { "fps",      required_argument, NULL, 'f' },
        { "fov",      required_argument, NULL, 'v' },
        { "seed",     required_argument, NULL, 'e' },
        { "color",    required_argument, NULL, 'c' },
        { "map",      no_argument,       NULL, 'm' },
        { "no-map",   no_argument,       NULL, 'M' },
        { "pos",      required_argument, NULL, 'p' },
        { "angle",    required_argument, NULL, 'a' },
        { "time",     required_argument, NULL, 't' },
        { "help",     no_argument,       NULL, 'h' },
        { "version",  no_argument,       NULL, 'V' },
        { NULL, 0, NULL, 0 }
    };

    int c;
    while ((c = getopt_long(argc, argv, "h", long_options, NULL)) != -1) {
        switch (c) {
        case 's':
            opt.snapshot_set = true;
            opt.snapshot_path = optarg;
            break;
        case 'b':
            opt.bench_set = true;
            opt.bench_frames = atoi(optarg);
            if (opt.bench_frames < 1) opt.bench_frames = 1;
            if (opt.bench_frames > 100000) opt.bench_frames = 100000;
            break;
        case 'w':
            opt.width = atoi(optarg);
            opt.width_given = true;
            break;
        case 'H':
            opt.height = atoi(optarg);
            opt.height_given = true;
            break;
        case 'f':
            opt.fps_limit = atoi(optarg);
            break;
        case 'v': {
            double value = atof(optarg);
            if (!isfinite(value) || !isfinite((float)value)) {
                fprintf(stderr, "voidcaster: --fov expects a finite number\n");
                return 2;
            }
            opt.fov = (float)value;
            break;
        }
        case 'e':
            opt.seed = parse_seed(optarg);
            break;
        case 'c':
            if (strcmp(optarg, "auto") == 0) opt.color = COLOR_AUTO;
            else if (strcmp(optarg, "truecolor") == 0) opt.color = COLOR_TRUECOLOR;
            else if (strcmp(optarg, "256") == 0) opt.color = COLOR_256;
            else {
                fprintf(stderr, "voidcaster: --color must be auto, truecolor, or 256\n");
                return 2;
            }
            break;
        case 'm':
            opt.map_mode = 1;
            break;
        case 'M':
            opt.map_mode = 0;
            break;
        case 'p':
            if (!parse_camera_position(optarg, &opt.pos)) {
                fprintf(stderr, "voidcaster: --pos expects X,Y\n");
                return 2;
            }
            opt.has_pos = true;
            break;
        case 'a': {
            double value = atof(optarg);
            if (!isfinite(value) || !isfinite((float)value)) {
                fprintf(stderr, "voidcaster: --angle expects a finite number\n");
                return 2;
            }
            opt.angle_degrees = (float)value;
            opt.has_angle = true;
            break;
        }
        case 't': {
            double value = atof(optarg);
            if (!isfinite(value)) {
                fprintf(stderr, "voidcaster: --time expects a finite number\n");
                return 2;
            }
            if (value < 0.0) value = 0.0;
            if (value > 1.0e6) value = 1.0e6;
            opt.time = value;
            break;
        }
        case 'h':
            print_usage(stdout, argv[0]);
            return 0;
        case 'V':
            printf("VOIDCASTER 1.0 // C11 software raycaster\n");
            return 0;
        default:
            print_usage(stderr, argv[0]);
            return 2;
        }
    }

    if (optind < argc) {
        fprintf(stderr, "voidcaster: unexpected argument '%s'\n", argv[optind]);
        return 2;
    }

    if (opt.snapshot_set && opt.bench_set) {
        fprintf(stderr, "voidcaster: choose either --snapshot or --bench\n");
        return 2;
    }
    if (opt.fps_limit < 10) opt.fps_limit = 10;
    if (opt.fps_limit > 240) opt.fps_limit = 240;
    if (opt.fov < 40.0f) opt.fov = 40.0f;
    if (opt.fov > 100.0f) opt.fov = 100.0f;
    if (opt.time < 0.0) opt.time = 0.0;

    if (opt.snapshot_set || opt.bench_set) {
        if (opt.width_given && !opt.height_given) {
            opt.height = opt.width * 9 / 16;
        } else if (!opt.width_given && opt.height_given) {
            opt.width = opt.height * 16 / 9;
        }
        if (opt.width < 32) opt.width = 32;
        if (opt.height < 32) opt.height = 32;
        if (opt.width > 4096) opt.width = 4096;
        if (opt.height > 2304) opt.height = 2304;
    }

    if (opt.snapshot_set) {
        return run_snapshot(&opt);
    }
    if (opt.bench_set) {
        return run_benchmark(&opt);
    }

    return run_interactive(&opt);
}
