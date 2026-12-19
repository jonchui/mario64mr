/* Headless test of the side course (course_level.c, unity_course.inc.h): its pipe takes Mario there, he keeps to its
 * line, falls bring him back, and a bot with only the stick and A plays it from its start to its flag, then goes home.
 * Run by run_room_objects_test.sh (TEST=course_test). Pictures of it go where STAGE_SNAPSHOTS says. */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/mario.h"
#include "game/camera.h"
#include "game/object_list_processor.h"
#include "pc/cliopts.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "snapshot.h"
#include "pc/course_level.h"
#include <sys/stat.h>
#include <unistd.h>

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
int sm64unity_render_current(void);
int sm64unity_carry(int, float, float, float, float, float, float);
int sm64unity_put_down(float, float, float);
int course_cleared(void);
int course_falls(void);
int course_checkpoint(void);
int course_level_number(void);
int course_level_failed(void);
const struct CourseLevel *course_current(void);

#define BOT_STEPS_MOST 3000
#define FULL_RIGHT 64
#define CASTLE_PIPE_X -2400.f
#define CASTLE_PIPE_Z 3700.f

static int failures;
#define CHECK(c, ...) do { int good = (c); printf(good ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); failures += !good; } while (0)

static void tick(uint16_t buttons, int8_t x, int8_t y) { sm64unity_tick(buttons, x, y); sm64unity_render_current(); }
static void ticks(int n) { while (n-- > 0) tick(0, 0, 0); }

static void shot(const char *name) {
    const char *dir = getenv("STAGE_SNAPSHOTS");
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.png", dir, name);
    snapshot(path, 960, 540);
}
static void overview(const char *name) {
    const char *dir = getenv("STAGE_SNAPSHOTS");
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.png", dir, name);
    float eye[3] = { -3500, 1700, 4300 }, at[3] = { -2500, 250, 0 };
    snapshot_from(path, 1280, 540, eye, at);
}
/* The whole course in three pictures, from a little above and to one side */
static void model_views(void) {
    const char *dir = getenv("STAGE_SNAPSHOTS");
    if (!dir) return;
    for (int i = 0; i < 3; i++) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/model_%d.png", dir, i + 1);
        float x = -5000.f + 5000.f * i;
        float eye[3] = { x - 1400.f, 2300.f, 5200.f }, at[3] = { x, 350.f, 0.f };
        snapshot_from(path, 1600, 800, eye, at);
    }
}

static void drop_mario(float x, float y, float z) {
    vec3f_set(gMarioState->pos, x, y, z);
    vec3f_set(gMarioState->vel, 0, 0, 0);
    gMarioState->forwardVel = 0;
    gMarioState->peakHeight = y;
    set_mario_action(gMarioState, ACT_FREEFALL, 0);
}

static int wait_for_area(int area) {
    for (int i = 0; i < 300 && gCurrAreaIndex != area; i++) tick(0, 0, 0);
    ticks(90);
    return gCurrAreaIndex == area;
}

/* A step of the bot: right, jumping at a wall or the end of the ground, and holding A while it rises */
static void bot_step(void) {
    struct MarioState *m = gMarioState;
    struct Surface *floor;
    float ahead = find_floor(m->pos[0] + 130.f, m->pos[1] + 400.f, 0.f, &floor);
    int grounded = !(m->action & ACT_FLAG_AIR);
    int blocked = ahead > m->pos[1] + 60.f, gap = ahead < m->pos[1] - 1000.f;
    static int held;
    if (grounded) held = !held && (blocked || gap);
    tick(held ? A_BUTTON : 0, FULL_RIGHT, 0);
}

/* A level file of the player's own */
#define OWN_LEVEL "; A level of our own\r\n....o\r\n.S.....g..#..F..E\r\n####################\r\n"
static char courses[1024];

static void put_file(const char *name, const char *text) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", courses, name);
    FILE *file = fopen(path, "wb");
    if (!file) { printf("can't write %s\n", path); exit(1); }
    fputs(text, file);
    fclose(file);
}
static void drop_file(const char *name) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", courses, name);
    unlink(path);
}
static void drop_files(void) {
    drop_file("a.txt");
    drop_file("b.txt");
    drop_file("errors.log");
}

/* Out by the pipe in or past the flag, as a player leaves, and back through the castle's */
static void go_in_again(float from_x) {
    if (gCurrAreaIndex == 3) {
        drop_mario(from_x, 800.f, 0.f);
        CHECK(wait_for_area(1), "out to the castle (area %d)", gCurrAreaIndex);
        ticks(60);
    }
    drop_mario(CASTLE_PIPE_X, 700.f, CASTLE_PIPE_Z);
    CHECK(wait_for_area(3), "and in again (area %d)", gCurrAreaIndex);
}

static void test_files(void) {
    printf("Level files:\n");
    put_file("b.txt", OWN_LEVEL);
    go_in_again(0.f);
    CHECK(course_level_number() == 1 && !course_level_failed() && course_current()->width == 20,
          "a file just put there is played (%d wide)", course_current()->width);
    CHECK(gMarioState->floorHeight == 150.f, "he stands on its ground (%.0f)", gMarioState->floorHeight);
    shot("own_level");
    int steps = 0;
    for (; steps < BOT_STEPS_MOST && !course_cleared() && gCurrAreaIndex == 3; steps++) bot_step();
    CHECK(course_cleared(), "the bot clears it (%d steps)", steps);
    go_in_again(course_current()->finish_x + 450.f);
    CHECK(course_level_number() == 2 && course_current()->width == 100, "cleared, the next is Ridgeway");
    go_in_again(course_level_x(course_current(), 1) + 75.f);
    CHECK(course_level_number() == 2, "not cleared, it's the same again");
    put_file("a.txt", "####\n#?##\n");
    go_in_again(course_level_x(course_current(), 1) + 75.f);
    CHECK(course_level_failed() && course_current()->width == 100, "a file that's no level: Ridgeway instead");
    shot("bad_file");
    char path[1200];
    snprintf(path, sizeof(path), "%s/errors.log", courses);
    CHECK(access(path, R_OK) == 0, "and the reason is written down");
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    gCLIOpts.SkipIntro = 1;
    snprintf(courses, sizeof(courses), "%s/courses", argc > 1 ? argv[1] : ".");
    drop_files();
    if (!sm64unity_init(argc > 1 ? argv[1] : ".")) { printf("init failed\n"); return 1; }
    sm64unity_mr_geometry(1);
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0, 0, 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        tick(i % 20 < 2 ? A_BUTTON : 0, 0, 0);
    }
    sm64unity_cursor(0, 0, 0);
    if (!gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS) { printf("never got into Castle Grounds\n"); return 1; }
    ticks(200);

    struct Surface *floor;
    float ground = find_floor(CASTLE_PIPE_X + 200.f, 1500.f, CASTLE_PIPE_Z, &floor);
    CHECK(floor && fabsf(ground - 260.f) < 60.f, "the course's pipe stands on the castle's ground (%.0f)", ground);
    shot("castle_pipes");
    drop_mario(CASTLE_PIPE_X, 700.f, CASTLE_PIPE_Z);
    CHECK(wait_for_area(3), "its pipe takes Mario to the course (area %d)", gCurrAreaIndex);
    struct MarioState *m = gMarioState;
    CHECK(m->floorHeight == 150.f && m->pos[1] < 400.f, "he stands at its start (%.0f %.0f %.0f)", m->pos[0], m->pos[1], m->pos[2]);
    shot("start");
    overview("overview");
    model_views();

    float x = m->pos[0];
    for (int i = 0; i < 20; i++) tick(0, FULL_RIGHT, 50);
    CHECK(m->pos[0] > x + 100.f && fabsf(m->pos[2]) < 1.f, "the stick's right takes him right, along the line (z %.1f)", m->pos[2]);
    ticks(30);
    x = m->pos[0];
    for (int i = 0; i < 12; i++) tick(0, -FULL_RIGHT, 0);
    CHECK(m->pos[0] < x - 20.f && fabsf(m->pos[2]) < 1.f, "its left, left");
    ticks(30);
    x = m->pos[0];
    for (int i = 0; i < 20; i++) tick(0, 0, 64);
    CHECK(fabsf(m->pos[0] - x) < 5.f && fabsf(m->pos[2]) < 1.f, "up and down, nowhere");

    ticks(60);
    float standing = gLakituState.pos[2], ground_y = m->pos[1], furthest = 0.f, highest = 0.f, drift = 0.f;
    float looking_at = gLakituState.focus[1];
    for (int i = 0; i < 12; i++) {
        tick(A_BUTTON, 0, 0);
        furthest = fmaxf(furthest, gLakituState.pos[2]);
        highest = fmaxf(highest, m->pos[1] - ground_y);
        drift = fmaxf(drift, fabsf(gLakituState.focus[1] - looking_at));
    }
    shot("jump");
    CHECK(highest > 150.f && furthest > standing + 600.f, "the camera stands back for a jump (%.0f, from %.0f)", furthest, standing);
    CHECK(drift < 5.f, "and stays on the ground he left (%.1f at most)", drift);
    for (int i = 0; i < 60 && (m->action & ACT_FLAG_AIR); i++) tick(0, 0, 0);
    CHECK(gLakituState.pos[2] > standing + 600.f, "until he lands (%.0f)", gLakituState.pos[2]);
    ticks(90);
    CHECK(fabsf(gLakituState.pos[2] - standing) < 20.f, "then comes back in (%.0f)", gLakituState.pos[2]);

    Vec3f stood;
    vec3f_copy(stood, m->pos);
    s16 unhurt = m->health;
    for (int i = 0; i < 30; i++) { sm64unity_carry(1, stood[0] + i * 10, -2000, 900, 0, 0, 0); tick(0, 0, 0); }
    CHECK(course_falls() == 0 && m->health == unhurt, "held by a hand below the course, he hasn't fallen off it");
    CHECK(sm64unity_put_down(stood[0] + 300, stood[1] + 500, 900) == 1, "put down off to one side of it");
    ticks(60);
    CHECK(fabsf(m->pos[2]) < 1.f && fabsf(m->pos[0] - stood[0] - 300) < 30.f && m->pos[1] >= 150.f,
          "he's on its line (%.0f %.0f %.0f)", m->pos[0], m->pos[1], m->pos[2]);
    sm64unity_carry(1, -7900, 400, 0, 0, 0, 0);
    tick(0, 0, 0);
    CHECK(sm64unity_put_down(-7900, 400, 0) == 0, "over no ground, he's back where he was picked up");
    ticks(60);
    CHECK(course_falls() == 0 && fabsf(m->pos[0] - stood[0] - 300) < 30.f, "with no fall counted (%.0f)", m->pos[0]);

    s16 health = m->health;
    drop_mario(course_current()->checkpoints[0][0] + 300.f, -800.f, 0.f);
    ticks(60);
    CHECK(course_falls() == 1 && m->pos[1] >= 150.f, "fallen off, he's back (%.0f %.0f)", m->pos[0], m->pos[1]);
    CHECK(m->health < health && m->health > 0x100, "a little the worse for it (%x, from %x)", m->health, health);

    float off_line = 0.f;
    int steps = 0, halfway = 0;
    for (; steps < BOT_STEPS_MOST && !course_cleared() && gCurrAreaIndex == 3; steps++) {
        bot_step();
        if (fabsf(m->pos[2]) > off_line) off_line = fabsf(m->pos[2]);
        if (!halfway && course_checkpoint() == 2 && m->pos[0] > course_current()->checkpoints[2][0] + 1000.f) { halfway = 1; shot("terraces"); }
        if (steps % 150 == 0) printf("  bot: step %d, x %.0f y %.0f, checkpoint %d, falls %d, health %x\n", steps, m->pos[0],
                                     m->pos[1], course_checkpoint(), course_falls(), m->health);
    }
    CHECK(course_cleared(), "a bot gets to the flag (%d steps, %d falls, %d coins)", steps, course_falls() - 1, m->numCoins);
    CHECK(course_checkpoint() == course_current()->checkpoint_count - 1, "by every checkpoint");
    CHECK(off_line < 40.f, "never far off the line (%.1f at most)", off_line);
    ticks(30);
    shot("finish");

    drop_mario(course_current()->finish_x + 450.f, 800.f, 0.f);
    CHECK(wait_for_area(1), "the pipe past the flag takes him home (area %d)", gCurrAreaIndex);
    ticks(60);
    CHECK(fabsf(gMarioState->pos[0] - CASTLE_PIPE_X) < 800.f, "by the pipe he left from");
    test_files();
    drop_files();
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
