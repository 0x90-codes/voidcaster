/*
 * VOIDCASTER - procedural texture generation.
 *
 * Every surface is painted by code.  The style deliberately mixes low
 * resolution pixel art with a restrained phosphor/ember palette: cold
 * stone, oxidised metal, moss, old wood, cyan arcana and warm firelight.
 */
#include "textures.h"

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
