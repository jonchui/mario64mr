/* Headless test of build mode (unity_build.inc.h): the side course built on while the game runs, and played. Run by
 * run_room_objects_test.sh (TEST=build_test). Pictures of it go where STAGE_SNAPSHOTS says. */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "behavior_data.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/mario.h"
#include "game/object_list_processor.h"
#include "game/segment2.h"
#include "engine/behavior_script.h"
#include "engine/math_util.h"
#include "engine/surface_collision.h"
#include "pc/cliopts.h"
#include "pc/course_level.h"
#include "snapshot.h"

int sm64unity_init(const char *);
int sm64unity_tick(uint16_t, int8_t, int8_t);
int sm64unity_stage(void);
void sm64unity_cursor(int, float, float);
void sm64unity_mr_geometry(int);
int sm64unity_render_current(void);
int sm64unity_carry_mode(void);
int sm64unity_carry(int, float, float, float, float, float, float);
int sm64unity_build_can(void);
int sm64unity_build(int);
const char *sm64unity_build_cells(float *, int *, int *, int *);
int sm64unity_build_press(int, int, int);
void sm64unity_build_take(int);
void sm64unity_build_drag(int, int, int);
void sm64unity_build_release(void);
int sm64unity_build_undo(void);
int sm64unity_build_unsaved(void);
int course_cleared(void);
int course_falls(void);
const struct CourseLevel *course_current(void);

#define CASTLE_PIPE_X -2400.f
#define CASTLE_PIPE_Z 3700.f
#define FULL_RIGHT 64
#define ERASER '.'

static int failures;
#define CHECK(c, ...) do { int good = (c); printf(good ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); failures += !good; } while (0)

static void tick(int8_t x) { sm64unity_tick(0, x, 0); sm64unity_render_current(); }
static void ticks(int n) { while (n-- > 0) tick(0); }
static float middle_x(int column) { return course_level_x(course_current(), column) + COURSE_CELL / 2; }

static void shot(const char *name, float x) {
    const char *dir = getenv("STAGE_SNAPSHOTS");
    if (!dir) return;
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.png", dir, name);
    float eye[3] = { x - 500.f, 1100.f, 2700.f }, at[3] = { x, 450.f, 0.f };
    snapshot_from(path, 1280, 720, eye, at);
}

static float ground_at(int column, float from_y) {
    struct Surface *floor;
    return find_floor(middle_x(column), from_y, 0.f, &floor);
}

static int objects_of(const BehaviorScript *behavior) {
    const BehaviorScript *script = segmented_to_virtual(behavior);
    int found = 0;
    for (int i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        found += (gObjectPool[i].activeFlags & ACTIVE_FLAG_ACTIVE) && gObjectPool[i].behavior == script;
    }
    return found;
}

static struct Object *object_near(const BehaviorScript *behavior, float x) {
    const BehaviorScript *script = segmented_to_virtual(behavior);
    for (int i = 0; i < OBJECT_POOL_CAPACITY; i++) {
        struct Object *o = &gObjectPool[i];
        if ((o->activeFlags & ACTIVE_FLAG_ACTIVE) && o->behavior == script && fabsf(o->oPosX - x) < COURSE_CELL) return o;
    }
    return NULL;
}

static int cells_of(char kind) {
    int found = 0;
    for (int row = 0; row < COURSE_ROWS_MOST; row++) {
        for (int column = 0; column < course_current()->width; column++) found += course_current()->cells[row][column] == kind;
    }
    return found;
}

/* A piece taken from the chest and put down at a cell, by way of another, as a hand does */
static void put(char piece, int column, int row) {
    sm64unity_build_take(piece);
    tick(0);
    sm64unity_build_drag(1, column, row + 1);
    tick(0);
    sm64unity_build_drag(1, column, row);
    tick(0);
    sm64unity_build_release();
    tick(0);
}

static void move(int from_column, int from_row, int column, int row) {
    sm64unity_build_press(0, from_column, from_row);
    tick(0);
    sm64unity_build_drag(1, column, row);
    tick(0);
    sm64unity_build_release();
    tick(0);
}

static void drop_mario(float x, float y, float z) {
    vec3f_set(gMarioState->pos, x, y, z);
    vec3f_set(gMarioState->vel, 0, 0, 0);
    gMarioState->forwardVel = 0;
    gMarioState->peakHeight = y;
    set_mario_action(gMarioState, ACT_FREEFALL, 0);
}

static int wait_for_area(int area) {
    for (int i = 0; i < 300 && gCurrAreaIndex != area; i++) tick(0);
    ticks(90);
    return gCurrAreaIndex == area;
}

static int into_the_course(void) {
    drop_mario(CASTLE_PIPE_X, 700.f, CASTLE_PIPE_Z);
    return wait_for_area(3);
}

static int start_game(const char *save) {
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(save)) return 0;
    sm64unity_mr_geometry(1);
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) { sm64unity_tick(i % 20 < 2 ? START_BUTTON : 0, 0, 0); sm64unity_render_current(); }
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        sm64unity_tick(i % 20 < 2 ? A_BUTTON : 0, 0, 0);
        sm64unity_render_current();
    }
    sm64unity_cursor(0, 0, 0);
    ticks(200);
    return gMarioObject && gCurrLevelNum == LEVEL_CASTLE_GROUNDS;
}

static void test_building(void) {
    struct MarioState *m = gMarioState;
    printf("Building:\n");
    float stood[2] = { m->pos[0], m->pos[1] };
    int coins = objects_of(bhvYellowCoin), goombas = objects_of(bhvGoomba), all = cells_of('o');
    CHECK(sm64unity_build_can() && sm64unity_build(1), "it begins in the side course");
    ticks(60);
    CHECK(fabsf(m->pos[0] - stood[0]) < 1.f && fabsf(m->pos[1] - stood[1]) < 1.f, "Mario's held where he was");
    CHECK(objects_of(bhvYellowCoin) == all && objects_of(bhvGoomba) == goombas, "every coin and enemy's there, once (%d coins, from %d)", objects_of(bhvYellowCoin), coins);
    struct Object *goomba = object_near(bhvGoomba, middle_x(17));
    CHECK(goomba != NULL, "an enemy is where it was built");
    for (int i = 0; i < 200; i++) tick(0);
    goomba = object_near(bhvGoomba, middle_x(17));
    CHECK(goomba && fabsf(goomba->oPosX - middle_x(17)) < 30.f, "and stays there");
    shot("building", middle_x(7));

    put('#', 6, 4);
    CHECK(ground_at(6, 2000.f) == 5 * COURSE_CELL, "a block put down is ground to stand on (%.0f)", ground_at(6, 2000.f));
    sm64unity_build_press('=', 8, 6);
    sm64unity_build_drag(1, 11, 6);
    tick(0);
    sm64unity_build_release();
    CHECK(ground_at(8, 2000.f) == 7 * COURSE_CELL && ground_at(10, 2000.f) == 7 * COURSE_CELL, "a row of planks, laid in one stroke");
    put('o', 9, 8);
    ticks(5);
    CHECK(objects_of(bhvYellowCoin) == all + 1 && object_near(bhvYellowCoin, middle_x(9)), "a coin");
    put('g', 5, 2);
    ticks(5);
    CHECK(objects_of(bhvGoomba) == goombas + 1, "an enemy");
    shot("built", middle_x(7));
    CHECK(ground_at(10, 500.f) == COURSE_CELL && ground_at(6, 500.f) == COURSE_CELL, "the ground that was there still is");

    sm64unity_build_press(0, 6, 4);
    sm64unity_build_drag(0, 0, 0);
    tick(0);
    CHECK(ground_at(6, 2000.f) == COURSE_CELL, "carried out of the level, it isn't in it");
    sm64unity_build_drag(1, 6, 5);
    CHECK(ground_at(6, 2000.f) == 6 * COURSE_CELL, "and in it again, it is");
    sm64unity_build_release();
    CHECK(sm64unity_build_undo() && ground_at(6, 2000.f) == 5 * COURSE_CELL, "undone, it's back where it was");
    CHECK(!sm64unity_build_unsaved(), "it's saved");
    for (int i = 0; i < 300; i++) {
        sm64unity_build_press('#', i % 60, 10 + i % 7);
        sm64unity_build_drag(1, 60 - i % 60, 10);
        tick(0);
        sm64unity_build_release();
        sm64unity_build_undo();
    }
    CHECK(ground_at(6, 2000.f) == 5 * COURSE_CELL && objects_of(bhvYellowCoin) == all + 1, "300 strokes and undos later, it's the same");
}

static void test_playing(void) {
    struct MarioState *m = gMarioState;
    printf("Playing it:\n");
    m->health = 0x300;
    float held = m->pos[1];
    sm64unity_carry(0, m->pos[0], held + 300.f, 0.f, 0.f, 0.f, 0.f);
    ticks(5);
    CHECK(sm64unity_carry_mode() == 1 && fabsf(m->pos[1] - held) < 1.f, "let go of by something else, he's held again");
    CHECK(!sm64unity_build(0) && sm64unity_carry_mode() == 0, "done, Mario's let go of");
    ticks(60);
    CHECK(m->pos[1] >= COURSE_CELL && m->health == 0x880 && course_falls() == 0, "he stands on the ground, well (%.0f, %x)", m->pos[1], m->health);
    drop_mario(middle_x(9), 2000.f, 0.f);
    ticks(90);
    CHECK(fabsf(m->pos[1] - 7 * COURSE_CELL) < 5.f, "he lands on the planks built (%.0f)", m->pos[1]);
    float x = m->pos[0];
    for (int i = 0; i < 15; i++) tick(FULL_RIGHT);
    CHECK(m->pos[0] > x + 60.f, "and walks along them");

    drop_mario(middle_x(4), 1000.f, 0.f);
    ticks(60);
    CHECK(sm64unity_build(1), "building again");
    int row = (int) (m->pos[1] / COURSE_CELL);
    for (int up = 0; up < 3; up++) put('#', 4, row + up);
    sm64unity_build(0);
    ticks(60);
    CHECK(fabsf(m->pos[1] - (row + 3) * COURSE_CELL) < 5.f, "built in, he's put on top (%.0f)", m->pos[1]);
    sm64unity_build(1);
    sm64unity_build_press(ERASER, 4, COURSE_ROWS_MOST - 1);
    sm64unity_build_drag(1, 4, 0);
    sm64unity_build_release();
    sm64unity_build(0);
    ticks(60);
    CHECK(course_falls() == 0 && m->pos[1] >= COURSE_CELL && m->health == 0x880, "with no ground left under him, he starts again unhurt (%.0f)", m->pos[0]);
}

static void test_flag_and_pipes(void) {
    struct MarioState *m = gMarioState;
    const struct CourseLevel *level = course_current();
    printf("The flag and the pipes:\n");
    CHECK(sm64unity_build(1), "building again");
    int flag = 0, flag_row = 0;
    for (int row = 0; row < COURSE_ROWS_MOST; row++) {
        for (int column = 0; column < level->width; column++) if (level->cells[row][column] == 'F') { flag = column; flag_row = row; }
    }
    move(flag, flag_row, 9, 7);
    CHECK(level->finish_x == (int) middle_x(9), "the flag's moved");
    shot("flag", middle_x(7));
    sm64unity_build(0);
    ticks(10);
    CHECK(!course_cleared(), "not cleared yet");
    drop_mario(middle_x(8), 7 * COURSE_CELL + 50.f, 0.f);
    for (int i = 0; i < 60 && !course_cleared(); i++) tick(FULL_RIGHT);
    CHECK(course_cleared(), "past it there, the course is cleared");
    CHECK(sm64unity_build(1) && !course_cleared(), "built on again, it isn't");
    move(9, 7, flag, flag_row);
    sm64unity_build(0);
}

static void test_coming_back(void) {
    static char cells[COURSE_ROWS_MOST][COURSE_COLUMNS_MOST];
    printf("Coming back:\n");
    memcpy(cells, course_current()->cells, sizeof(cells));
    ticks(30);
    sm64unity_build(1);
    drop_mario(0.f, 500.f, 0.f);
    sm64unity_build(0);
    drop_mario(middle_x(1), 800.f, 0.f);
    CHECK(wait_for_area(1) && !sm64unity_build_can() && !sm64unity_build(1), "out by the pipe: the castle can't be built on");
    ticks(60);
    CHECK(into_the_course(), "in again");
    CHECK(memcmp(cells, course_current()->cells, sizeof(cells)) == 0, "it's as it was built");
    ticks(60);
    CHECK(gMarioState->pos[1] >= COURSE_CELL && course_falls() == 0, "and can be played");
}

int main(int argc, char **argv) {
    const char *save = argc > 1 ? argv[1] : ".";
    char built[1200];
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 1; i < 10; i++) {
        snprintf(built, sizeof(built), "%s/courses/my-level-%d.txt", save, i);
        unlink(built);
    }
    if (!start_game(save)) { printf("never got into Castle Grounds\n"); return 1; }
    CHECK(!sm64unity_build_can() && !sm64unity_build(1), "nothing to build on at the castle");
    if (!into_the_course()) { printf("never got into the course\n"); return 1; }
    test_building();
    test_playing();
    test_flag_and_pipes();
    test_coming_back();
    snprintf(built, sizeof(built), "%s/courses/my-level-1.txt", save);
    CHECK(access(built, R_OK) == 0, "saved as a level of its own");
    unlink(built);
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
