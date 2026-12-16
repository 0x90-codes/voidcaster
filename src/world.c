/*
 * VOIDCASTER - the Umbral Reliquary.
 *
 * The map is authored as ASCII so the level can be edited without a tool.
 * Walls are solid cells; doors live in otherwise open cells and are tested
 * as thin sliding planes by the renderer.
 */
#include "world.h"

#include <stdio.h>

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
