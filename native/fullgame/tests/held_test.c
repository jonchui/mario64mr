/* Mario held by a hand (sm64unity_carry) where the level has no floor under him: past the castle's walls, where the
 * paintings look at the floor he is over (geo_painting_update), and the same around another level. Nothing may crash */
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "level_table.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/mario.h"
#include "game/object_list_processor.h"
#include "engine/surface_collision.h"
#include "pc/cliopts.h"

int sm64unity_init(const char *); int sm64unity_tick(uint16_t, int8_t, int8_t); int sm64unity_stage(void);
void sm64unity_cursor(int, float, float); void sm64unity_mr_geometry(int); int sm64unity_render_current(void);
int sm64unity_carry(int, float, float, float, float, float, float);
int sm64unity_put_down(float, float, float);
void sm64unity_draw_far(int);
void initiate_warp(s16, s16, s16, s32);
extern s16 sCurrPlayMode;
extern s16 gDialogID;

static int failures;
#define CHECK(ok, ...) do { printf((ok) ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); failures += !(ok); } while (0)

static void tick(uint16_t buttons) { sm64unity_tick(buttons, 0, 0); sm64unity_render_current(); }

static int go_to(int level, int entrance) {
    initiate_warp(level, 1, entrance, 0);
    sCurrPlayMode = 4; /* (change level) */
    for (int i = 0; i < 400 && gCurrLevelNum != level; i++) tick(0);
    for (int i = 0; i < 400 && (!gMarioObject || (gMarioState->action & ACT_GROUP_MASK) == ACT_GROUP_CUTSCENE
                                || (gMarioState->action & ACT_FLAG_AIR)); i++) tick(i % 20 < 2 ? A_BUTTON : 0);
    for (int i = 0; i < 600 && (i < 90 || gDialogID != -1); i++) tick(gDialogID != -1 && i % 10 < 2 ? A_BUTTON : 0);
    return gCurrLevelNum == level && gMarioObject != NULL && gDialogID == -1;
}

/* Carries him out from where he stands, in every direction, a step at a time: how many steps had no floor under them */
static int carry_around(void) {
    Vec3f from = { gMarioState->pos[0], gMarioState->pos[1], gMarioState->pos[2] };
    int floorless = 0;
    for (int way = 0; way < 8; way++) {
        for (int step = 1; step <= 12; step++) {
            float x = from[0] + sinf(way * 0.7854f) * step * 1000.f, z = from[2] + cosf(way * 0.7854f) * step * 1000.f;
            struct Surface *floor = NULL;
            find_floor(x, from[1] + 200.f, z, &floor);
            floorless += floor == NULL;
            sm64unity_carry(1, x, from[1] + 200.f, z, 0, 0, 0);
            tick(0);
        }
    }
    sm64unity_put_down(from[0], from[1] + 50.f, from[2]);
    for (int i = 0; i < 60; i++) tick(0);
    return floorless;
}

static void test_level(int level, int entrance, const char *name) {
    printf("%s:\n", name);
    fflush(stdout);
    int there = go_to(level, entrance);
    CHECK(there, "there");
    s16 health = gMarioState->health;
    int floorless = carry_around();
    CHECK(floorless > 0, "held over no floor (%d times), the game goes on", floorless);
    CHECK(gCurrLevelNum == level && gMarioState->floor != NULL && gMarioState->health == health, "put back, he stands there unhurt");
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(argv[1])) return 1;
    sm64unity_mr_geometry(1);
    sm64unity_draw_far(1); /* (a diorama: every room of the castle is drawn, with its paintings) */
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) { sm64unity_cursor(1, 62, 77); tick(i % 20 < 2 ? A_BUTTON : 0); }
    sm64unity_cursor(0, 0, 0);
    for (int i = 0; i < 300; i++) tick(0);
    test_level(LEVEL_BOB, 0x0A, "Bob-omb Battlefield");
    test_level(LEVEL_CASTLE, 0x00 /* (the front door) */, "Inside the castle, with its paintings");
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
