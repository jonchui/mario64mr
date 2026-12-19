/* Every kind of creature in the game's own levels (unity_creatures.inc.h), picked up by a pinch, carried over no ground,
 * put down elsewhere and dropped off the level: nothing may crash, or be lost. CREATURES_ONLY=<level> tries one */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <dlfcn.h>
#include <ultra64.h>
#include "sm64.h"
#include "types.h"
#include "object_fields.h"
#include "object_constants.h"
#include "behavior_data.h"
#include "level_table.h"
#include "game/level_update.h"
#include "game/area.h"
#include "game/mario.h"
#include "game/object_list_processor.h"
#include "engine/surface_collision.h"
#include "pc/cliopts.h"

int sm64unity_init(const char *); int sm64unity_tick(uint16_t, int8_t, int8_t); int sm64unity_stage(void);
void sm64unity_cursor(int, float, float); void sm64unity_mr_geometry(int); int sm64unity_render_current(void);
void sm64unity_draw_far(int);
int sm64unity_creatures(float *, int);
int sm64unity_object_grab(float, float, float, float);
int sm64unity_object_hold(float, float, float);
void sm64unity_object_release(float, float, float);
struct Object *unity_held_object(void);
int sm64unity_room_mesh(const s16 *, int);
int sm64unity_object_hold_room(float, float, float);
int sm64unity_object_release_room(float, float, float);
void sm64unity_room_objects_return(void);
int unity_object_in_room(struct Object *);
const BehaviorScript *unity_creature_kind(int, int *);
void initiate_warp(s16, s16, s16, s32);
struct Object *spawn_object(struct Object *, s32, const BehaviorScript *);
extern s16 sCurrPlayMode;
extern s16 gDialogID;

static int failures;
#define CHECK(ok, ...) do { int passed = (ok) != 0; printf(passed ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); failures += !passed; } while (0)

static void tick(uint16_t buttons) {
    if (gMarioState) gMarioState->health = 0x880;
    sm64unity_tick(buttons, 0, 0);
    sm64unity_render_current();
}
static void read_on(int i) { tick(gDialogID != -1 && i % 10 < 2 ? A_BUTTON : 0); }

static int go_to(int level, int area) {
    initiate_warp(level, area, 0x0A, 0);
    sCurrPlayMode = 4; /* (change level) */
    for (int i = 0; i < 400 && (gCurrLevelNum != level || gCurrAreaIndex != area || i < 5); i++) tick(0);
    for (int i = 0; i < 400 && (!gMarioObject || (gMarioState->action & ACT_GROUP_MASK) == ACT_GROUP_CUTSCENE
                                || (gMarioState->action & ACT_FLAG_AIR)); i++) tick(i % 20 < 2 ? A_BUTTON : 0);
    for (int i = 0; i < 600 && (i < 60 || gDialogID != -1); i++) read_on(i);
    return gCurrLevelNum == level && gCurrAreaIndex == area && gMarioObject != NULL;
}

static const char *name_of(const void *behavior) {
    Dl_info info;
    return dladdr(behavior, &info) && info.dli_sname ? info.dli_sname : "?";
}
static int same(struct Object *o, const BehaviorScript *behavior) {
    return (o->activeFlags & ACTIVE_FLAG_ACTIVE) && o->behavior == behavior;
}
static float apart(struct Object *o, const float p[3]) {
    return sqrtf((o->oPosX - p[0]) * (o->oPosX - p[0]) + (o->oPosY - p[1]) * (o->oPosY - p[1]) + (o->oPosZ - p[2]) * (o->oPosZ - p[2]));
}
static int hold(const float p[3], int n) {
    int held = 1;
    for (int i = 0; i < n && held; i++) { held = sm64unity_object_hold(p[0], p[1], p[2]); read_on(i); }
    return held;
}

static const BehaviorScript *tried[200];
static int tried_count;
static int tried_before(const BehaviorScript *b) {
    for (int i = 0; i < tried_count; i++) if (tried[i] == b) return 1;
    return 0;
}
static int picked(const BehaviorScript *b) { return tried_before(segmented_to_virtual(b)); }

/* Out into your room (a bare floor), 3 s there, and back. What became of it */
static const char *out_and_back(struct Object *o) {
    static const s16 ground[18] = { -3000, 0, -3000, -3000, 0, 3000, 3000, 0, 3000, -3000, 0, -3000, 3000, 0, 3000, 3000, 0, -3000 };
    const BehaviorScript *b = o->behavior;
    if (!same(o, b)) return "gone before";
    sm64unity_room_mesh(ground, 2);
    float middle = o->oPosY - o->hitboxDownOffset + 20;
    if (sm64unity_object_grab(o->oPosX, middle, o->oPosZ, 150.f) != 1 || unity_held_object() != o) {
        if (unity_held_object()) sm64unity_object_release(0, 0, 0);
        return "not picked up for the room";
    }
    if (sm64unity_object_hold_room(0, 900, 0) == -1) { sm64unity_object_release(0, 0, 0); return "stays in its level"; }
    for (int i = 0; i < 10; i++) { sm64unity_object_hold_room(i * 20, 900, 0); read_on(i); }
    if (!same(o, b)) return "gone of itself in the room";
    if (!unity_object_in_room(o)) return "FAIL: not in the room";
    sm64unity_object_release_room(0, 0, 0);
    for (int i = 0; i < 90; i++) read_on(i);
    if (!same(o, b)) return "gone of itself in the room";
    sm64unity_room_objects_return();
    if (unity_object_in_room(o)) return "FAIL: still in the room";
    for (int i = 0; i < 30; i++) read_on(i);
    return same(o, b) ? "out and back" : "gone once back";
}

/* One held by the pinch at `at` */
static void try_one(struct Object *o, const float at[3]) {
    const BehaviorScript *b = o->behavior;
    const char *name = name_of(b);
    if (tried_count < 200) tried[tried_count++] = b;
    float from[3] = { o->oPosX, o->oPosY, o->oPosZ }, offset[3];
    for (int i = 0; i < 3; i++) offset[i] = from[i] - at[i];
    /* up and along with the hand, then past the level's end, over nothing */
    float up[3] = { at[0], at[1] + 600, at[2] }, off[3] = { 20000, at[1], at[2] };
    int held = hold(up, 20);
    float expected[3] = { up[0] + offset[0], up[1] + offset[1], up[2] + offset[2] };
    float strayed = held ? apart(o, expected) : 0;
    held = held && hold(off, 20);
    /* let go of out there: back where it was */
    if (held) sm64unity_object_release(0, 0, 0);
    float back = held ? apart(o, from) : 0;
    /* again, and let go of over the ground a little way off */
    float there = -1, later = -1;
    if (held) {
        read_on(0);
        float again[3] = { o->oPosX - offset[0], o->oPosY - offset[1], o->oPosZ - offset[2] };
        if (sm64unity_object_grab(again[0], again[1], again[2], 100.f) == 1 && unity_held_object() == o) {
            /* (over Mario, where there's ground) */
            float over[3] = { gMarioObject->oPosX + 400 - offset[0], gMarioObject->oPosY + 300 - offset[1], gMarioObject->oPosZ - offset[2] };
            held = hold(over, 10);
            if (held) {
                sm64unity_object_release(0, 0, 0);
                float left[3] = { o->oPosX, o->oPosY, o->oPosZ };
                read_on(0); read_on(1);
                there = same(o, b) ? apart(o, left) : -2;
                for (int i = 0; i < 60; i++) read_on(i);
                later = same(o, b) ? apart(o, left) : -2;
            }
        }
        if (unity_held_object()) sm64unity_object_release(0, 0, 0);
    }
    int chained = b == segmented_to_virtual(bhvChainChomp); /* (back at its post) */
    int school = b == segmented_to_virtual(bhvFish); /* (back to the others) */
    /* (a sleeping boss put down in the air is on the ground at once, 300 down) */
    int ok = strayed < 5 && back < 5 && (chained || school || there < 305);
    const char *room = out_and_back(o);
    ok = ok && strncmp(room, "FAIL", 4);
    printf("%s%-30s held within %.0f, off the level back within %.0f, put down: moved %.0f at once, %.0f in 2 s%s; room: %s\n",
           ok ? "  ok   " : "  FAIL ", name, strayed, back, there, later, held ? "" : " (gone of itself)", room);
    failures += !ok;
}

static void try_level(int level, int area, const char *name) {
    const char *only = getenv("CREATURES_ONLY");
    if (only && atoi(only) != level) return;
    printf("%s (%d):\n", name, level);
    int there = go_to(level, area);
    if (!there) { CHECK(0, "there (level %d, area %d)", gCurrLevelNum, gCurrAreaIndex); return; }
    static float all[256 * 4];
    int skip = 0;
    for (int round = 0; round < 300; round++) {
        int n = sm64unity_creatures(all, 256);
        if (skip >= n || gCurrLevelNum != level || !gMarioObject) break;
        float *at = all + skip * 4;
        if (sm64unity_object_grab(at[0], at[1], at[2], 1.f) != 1) { skip++; continue; }
        struct Object *o = unity_held_object();
        if (tried_before(o->behavior)) { float p[3] = { at[0], at[1], at[2] }; hold(p, 0); sm64unity_object_release(0, 0, 0); skip++; continue; }
        float p[3] = { at[0], at[1], at[2] };
        try_one(o, p);
    }
}

/* The kinds the levels' first acts don't have: one beside Mario, by itself */
static void try_rest(void) {
    int part;
    const BehaviorScript *b;
    printf("The rest, one by one:\n");
    if (!go_to(LEVEL_BOB, 1)) { CHECK(0, "there"); return; }
    for (int i = 0; (b = unity_creature_kind(i, &part)) != NULL; i++) {
        if (part || tried_before(b) || b == segmented_to_virtual(bhvEyerokHand)
            || b == segmented_to_virtual(bhvMontyMole)) continue; /* (a hand needs its Eyerok, a mole its holes) */
        struct Object *o = spawn_object(gMarioObject, MODEL_GOOMBA, b);
        o->oPosX += 500; o->oPosY += 200;
        o->oHomeX = o->oPosX; o->oHomeY = o->oPosY; o->oHomeZ = o->oPosZ;
        o->parentObj = o;
        read_on(0); read_on(1);
        if (!same(o, b)) { printf("       %-30s isn't there by itself\n", name_of(b)); continue; }
        if (sm64unity_object_grab(o->oPosX, o->oPosY, o->oPosZ, 300.f) != 1 || unity_held_object() != o) {
            if (unity_held_object()) sm64unity_object_release(0, 0, 0);
            printf("       %-30s isn't to be seen, or another's nearer\n", name_of(b));
            o->activeFlags = 0;
            continue;
        }
        float at[3] = { o->oPosX, o->oPosY, o->oPosZ };
        try_one(o, at);
        if (same(o, b)) o->activeFlags = 0;
        read_on(0);
    }
}

static struct Object *find(const BehaviorScript *behavior) {
    const BehaviorScript *b = segmented_to_virtual(behavior);
    for (int i = 0; i < OBJECT_POOL_CAPACITY; i++)
        if ((gObjectPool[i].activeFlags & ACTIVE_FLAG_ACTIVE) && gObjectPool[i].behavior == b) return &gObjectPool[i];
    return NULL;
}
/* A boss awake, Mario before it: carried about, put down by him, and it goes on fighting */
static void try_awake(int level, const BehaviorScript *behavior, const char *name) {
    const char *only = getenv("CREATURES_ONLY");
    if (only && atoi(only) != level) return;
    printf("%s, awake:\n", name);
    struct Object *o;
    if (!go_to(level, 1) || !(o = find(behavior))) { CHECK(0, "there"); return; }
    const BehaviorScript *b = o->behavior;
    int asleep = o->oAction;
    for (int i = 0; i < 900 && (i < 300 || gDialogID != -1); i++) {
        if (i % 60 == 0 && gDialogID == -1) {
            gMarioState->pos[0] = o->oPosX + 350; gMarioState->pos[1] = o->oPosY + 20; gMarioState->pos[2] = o->oPosZ;
        }
        read_on(i);
    }
    CHECK(same(o, b) && o->oAction != asleep, "it's up (%d, was %d)", o->oAction, asleep);
    float from[3] = { o->oPosX, o->oPosY, o->oPosZ };
    CHECK(sm64unity_object_grab(from[0], from[1] + 100, from[2], 50.f) == 1 && unity_held_object() == o, "a pinch picks it up");
    float up[3] = { from[0] + 300, from[1] + 800, from[2] };
    CHECK(hold(up, 90) && o->oPosY > from[1] + 600, "it hangs there, %.0f up", o->oPosY - from[1]);
    float down[3] = { from[0] + 300, from[1] + 200, from[2] };
    hold(down, 10);
    sm64unity_object_release(0, 0, 0);
    for (int i = 0; i < 300; i++) read_on(i);
    CHECK(same(o, b) && gCurrLevelNum == level && fabsf(o->oPosY - from[1]) < 600, "put down, it goes on (%d, %.0f over where it stood)", o->oAction, o->oPosY - from[1]);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    gCLIOpts.SkipIntro = 1;
    if (!sm64unity_init(argv[1])) return 1;
    sm64unity_mr_geometry(1);
    sm64unity_draw_far(1); /* (a diorama) */
    for (int i = 0; i < 2000 && sm64unity_stage() != 2; i++) tick(i % 20 < 2 ? START_BUTTON : 0);
    for (int i = 0; i < 2000 && (sm64unity_stage() != 3 || !gMarioObject || gCurrLevelNum != LEVEL_CASTLE_GROUNDS); i++) {
        sm64unity_cursor(1, 62, 77);
        tick(i % 20 < 2 ? A_BUTTON : 0);
    }
    sm64unity_cursor(0, 0, 0);
    for (int i = 0; i < 200; i++) tick(0);
    try_level(LEVEL_BOB, 1, "Bob-omb Battlefield");
    try_level(LEVEL_WF, 1, "Whomp's Fortress");
    try_level(LEVEL_JRB, 1, "Jolly Roger Bay");
    try_level(LEVEL_CCM, 1, "Cool, Cool Mountain");
    try_level(LEVEL_BBH, 1, "Big Boo's Haunt");
    try_level(LEVEL_HMC, 1, "Hazy Maze Cave");
    try_level(LEVEL_LLL, 1, "Lethal Lava Land");
    try_level(LEVEL_SSL, 1, "Shifting Sand Land");
    try_level(LEVEL_SSL, 2, "Its pyramid");
    try_level(LEVEL_DDD, 1, "Dire, Dire Docks");
    try_level(LEVEL_SL, 1, "Snowman's Land");
    try_level(LEVEL_WDW, 1, "Wet-Dry World");
    try_level(LEVEL_TTM, 1, "Tall, Tall Mountain");
    try_level(LEVEL_THI, 1, "Tiny-Huge Island");
    try_level(LEVEL_THI, 3, "Wiggler's cave");
    try_level(LEVEL_TTC, 1, "Tick Tock Clock");
    try_level(LEVEL_RR, 1, "Rainbow Ride");
    try_level(LEVEL_BITDW, 1, "Bowser in the Dark World");
    try_level(LEVEL_BOWSER_1, 1, "Bowser, the first");
    try_level(LEVEL_BOWSER_2, 1, "Bowser, the second");
    try_level(LEVEL_BOWSER_3, 1, "Bowser, the last");
    try_awake(LEVEL_BOB, bhvKingBobomb, "King Bob-omb");
    try_awake(LEVEL_WF, bhvWhompKingBoss, "The Whomp King");
    try_awake(LEVEL_BOWSER_1, bhvBowser, "Bowser");
    if (!getenv("CREATURES_ONLY")) try_rest();
    printf("%d kinds picked up\n", tried_count);
    if (!getenv("CREATURES_ONLY")) {
        CHECK(picked(bhvKingBobomb) && picked(bhvWhompKingBoss) && picked(bhvBowser) && picked(bhvWigglerHead)
              && (picked(bhvBigBully) || picked(bhvBigBullyWithMinions)), "the big bosses among them");
    }
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
