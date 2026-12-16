/*
 * VOIDCASTER - a terminal raycaster in C.
 *
 * Interactive game, headless PPM snapshots, and a renderer benchmark live
 * behind one executable.  There are no external assets or libraries.
 */
#define _DEFAULT_SOURCE

#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "render.h"
#include "terminal.h"
#include "textures.h"
#include "world.h"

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
