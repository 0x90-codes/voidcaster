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
#include "render.h"

#include <stdio.h>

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
