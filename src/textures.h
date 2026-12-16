/*
 * VOIDCASTER - procedural texture atlas.
 *
 * All art is generated at startup.  No image files, fonts, or external
 * libraries are required.  Sprites are stored with straight alpha in the
 * most significant byte; wall/floor/ceiling textures are opaque.
 */
#ifndef VOIDCASTER_TEXTURES_H
#define VOIDCASTER_TEXTURES_H

#include "common.h"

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
