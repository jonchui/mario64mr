/* Headless test of the bumper rails (unity_rails.inc.h): off, Mario goes over the edge; on, a stick pushed every way at
 * random never takes him over one, in levels over a pit and over lava, and he still jumps over them.
 * Run by run_room_objects_test.sh (TEST=rails_test). Pictures of them go where STAGE_SNAPSHOTS says. */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/mario.h"
#include "game/camera.h"
#include "game/object_list_processor.h"
#include "pc/cliopts.h"
#include "pc/unity_options.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "snapshot.h"
#include "pc/course_level.h"

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
int sm64unity_render_current(void);
void initiate_warp(s16, s16, s16, s32);
extern s16 gDialogID;
int course_falls(void);
int course_cleared(void);
int unity_rails_shown(void);
const struct CourseLevel *course_current(void);

#define FULL 64
#define WALK_STEPS 2400
#define WALK_TURNS 40 /* (steps the stick is held one way) */

static int failures;
#define CHECK(c, ...) do { int good = (c); printf(good ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); failures += !good; } while (0)

static void tick(uint16_t buttons, int8_t x, int8_t y) { sm64unity_tick(buttons, x, y); sm64unity_render_current(); }
static void ticks(int n) { while (n-- > 0) tick(0, 0, 0); }
static void rails(int on) { gUnityHandCheats[UNITY_HAND_RAILS] = on; }

static void shot(const char *name) {
    const char *dir = getenv("STAGE_SNAPSHOTS");
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.png", dir, name);
    snapshot(path, 960, 540);
}
/* From over and behind where he stands */
static void shot_from(const char *name, float x, float y, float z) {
    const char *dir = getenv("STAGE_SNAPSHOTS");
    if (!dir) return;
    char path[1024];
    float *at = gMarioState->pos, eye[3] = { at[0] + x, at[1] + y, at[2] + z };
    snprintf(path, sizeof(path), "%s/%s.png", dir, name);
    snapshot_from(path, 1280, 720, eye, at);
}

static void drop_mario(float x, float y, float z) {
    vec3f_set(gMarioState->pos, x, y, z);
    vec3f_set(gMarioState->vel, 0, 0, 0);
    gMarioState->forwardVel = 0;
    gMarioState->peakHeight = y;
    set_mario_action(gMarioState, ACT_FREEFALL, 0);
}

/* A step with nothing but what's being said to him read */
static void read_on(int i) { tick(gDialogID != -1 && i % 10 < 2 ? A_BUTTON : 0, 0, 0); }

static int go_to(int level) {
    initiate_warp(level, 1, 0x0A, 0);
    sCurrPlayMode = 4; /* (PLAY_MODE_CHANGE_LEVEL: level_update.c) */
    for (int i = 0; i < 400 && gCurrLevelNum != level; i++) tick(0, 0, 0);
    for (int i = 0; i < 400 && (!gMarioObject || (gMarioState->action & ACT_GROUP_MASK) == ACT_GROUP_CUTSCENE
                                || (gMarioState->action & ACT_FLAG_AIR)); i++) tick(i % 20 < 2 ? A_BUTTON : 0, 0, 0);
    for (int i = 0; i < 600 && (i < 90 || gDialogID != -1); i++) read_on(i);
    ticks(30);
    return gCurrLevelNum == level && gMarioObject != NULL && gDialogID == -1;
}

static int over_death(void) {
    struct MarioState *m = gMarioState;
    if (!m->floor) return 0;
    if (m->action == ACT_LAVA_BOOST) return 1;
    return (m->floor->type == SURFACE_DEATH_PLANE || m->floor->type == SURFACE_INSTANT_QUICKSAND);
}

/* The stick pushed one way after another at random, never a jump: how many times he went over an edge to his death.
 * He's put back where he began each time, and every so often */
static float walked;
static int walk(unsigned seed) {
    struct MarioState *m = gMarioState;
    Vec3f start;
    vec3f_copy(start, m->pos);
    int level = gCurrLevelNum, deaths = 0, x = 0, y = 0;
    srand(seed);
    for (int i = 0; i < WALK_STEPS && gCurrLevelNum == level; i++) {
        if (i % WALK_TURNS == 0) {
            float way = rand() % 360 * 3.14159f / 180;
            x = FULL * cosf(way);
            y = FULL * sinf(way);
        }
        m->health = 0x880;
        m->hurtCounter = 0;
        if (gDialogID != -1) { read_on(i); continue; }
        tick(0, x, y);
        walked += fabsf(m->forwardVel);
        if (over_death()) {
            deaths++;
            drop_mario(start[0], start[1] + 100, start[2]);
            ticks(20);
        } else if (i % 800 == 799) {
            drop_mario(start[0], start[1] + 100, start[2]);
            ticks(20);
        }
    }
    drop_mario(start[0], start[1] + 100, start[2]);
    ticks(40);
    return deaths;
}

static void test_level(int level, const char *name) {
    printf("%s:\n", name);
    rails(0);
    CHECK(go_to(level), "there (level %d, at %.0f %.0f %.0f)", gCurrLevelNum, gMarioState->pos[0], gMarioState->pos[1], gMarioState->pos[2]);
    int without = 0, with = 0;
    for (unsigned seed = 1; seed <= 4; seed++) without += walk(seed);
    CHECK(without > 0, "with no rails, he goes over the edge (%d times)", without);
    rails(1);
    ticks(60);
    clock_t from = clock();
    ticks(100);
    printf("       %d pieces of rail, %.2f ms a step drawn\n", unity_rails_shown(), (clock() - from) * 10. / CLOCKS_PER_SEC);
    CHECK(unity_rails_shown() > 0, "rails are drawn");
    char picture[64];
    snprintf(picture, sizeof(picture), "rails_%d", level);
    shot_from(picture, 900, 900, 1400);
    walked = 0.f;
    for (unsigned seed = 1; seed <= 4; seed++) with += walk(seed);
    CHECK(with == 0 && walked > 50000.f, "with them, never (%d times, in %.0f units walked)", with, walked);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    gCLIOpts.SkipIntro = 1;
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
    CHECK(!gUnityHandCheats[UNITY_HAND_RAILS], "rails are off until switched on");

    printf("The side course:\n");
    drop_mario(-2400.f, 700.f, 3700.f);
    for (int i = 0; i < 300 && gCurrAreaIndex != 3; i++) tick(0, 0, 0);
    ticks(90);
    struct MarioState *m = gMarioState;
    /* The first gap: where the ground ends */
    struct Surface *floor;
    float edge = m->pos[0];
    while (edge < 8000.f && find_floor(edge, 1500.f, 0.f, &floor) > -1000.f) edge += 10.f;
    float ground = find_floor(edge - 20.f, 1500.f, 0.f, &floor);
    printf("       a gap at %.0f, the ground there %.0f\n", edge, ground);
    drop_mario(edge - 300.f, ground + 100.f, 0.f);
    ticks(30);
    for (int i = 0; i < 60; i++) tick(0, FULL, 0);
    CHECK(course_falls() == 1, "with no rails, he runs into a gap (%d falls)", course_falls());
    rails(1);
    ticks(30);
    drop_mario(edge - 300.f, ground + 100.f, 0.f);
    ticks(30);
    for (int i = 0; i < 90; i++) tick(0, FULL, 0);
    CHECK(course_falls() == 1 && m->pos[0] > edge - 60.f && m->pos[0] <= edge, "with them, he's stopped at it (%.0f)", m->pos[0]);
    CHECK(fabsf(m->pos[1] - ground) < 5.f, "on the ground (%.0f)", m->pos[1]);
    shot("rails_course");
    float highest = m->pos[1];
    for (int i = 0; i < 12; i++) { tick(A_BUTTON, FULL, 0); highest = fmaxf(highest, m->pos[1]); }
    CHECK(m->pos[0] > edge + 60.f && highest > ground + 100.f, "and from there he still jumps over it (%.0f, %.0f up)", m->pos[0], highest - ground);

    test_level(LEVEL_BITDW, "Bowser in the Dark World, over a pit");
    test_level(LEVEL_BITS, "Bowser in the Sky, over a pit");
    test_level(LEVEL_LLL, "Lethal Lava Land, over lava");
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
