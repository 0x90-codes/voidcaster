/*
 * VOIDCASTER - software renderer.
 */
#ifndef VOIDCASTER_RENDER_H
#define VOIDCASTER_RENDER_H

#include "common.h"
#include "world.h"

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
