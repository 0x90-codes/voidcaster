/*
 * VOIDCASTER - map, doors, sprites and collision.
 */
#ifndef VOIDCASTER_WORLD_H
#define VOIDCASTER_WORLD_H

#include "common.h"
#include "textures.h"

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
