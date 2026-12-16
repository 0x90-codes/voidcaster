/*
 * VOIDCASTER - common helpers
 *
 * A small, asset-free software renderer.  Colours are packed as 0x00RRGGBB
 * in the framebuffer.  Sprite textures additionally use the high byte as
 * straight alpha (0xAARRGGBB).
 */
#ifndef VOIDCASTER_COMMON_H
#define VOIDCASTER_COMMON_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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
