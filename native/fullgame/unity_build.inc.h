/* Build mode (docs/build-mode.md): the side course's level, built on by hand while the game runs. Included after
 * unity_course.inc.h (in surface_load.c).
 *
 * - The host says when (sm64unity_build), and where the hand's strokes go, by the level's cells (course_edit.h).
 * - Building, Mario's held where he was, and everything in the level is where it was built, as it was: enemies stay
 *   put, coins are back.
 * - At each change the level's mesh, collision and objects are made again. Each stroke is saved (course_level_save).
 * - Done, the level starts over, Mario put down where he was held, or at its start with no ground there. */
#include "game/interaction.h"
#include "pc/course_edit.h"

#define BUILD_FULL_HEALTH 0x880

static struct {
    int on;
    float held_at[3]; /* (Mario) */
    int unsaved; /* (the last stroke couldn't be written) */
    struct CourseEdit edit;
} build;

extern int sm64unity_mario(float *state);
extern int sm64unity_put_down(float x, float y, float z);
extern int sm64unity_carry_mode(void);

static int building(void) { return build.on && course_here(); }

/* The spawn info an object of the level's own was made from, NULL for any other */
static struct SpawnInfo *build_spawn_of(struct Object *o) {
    if (o->respawnInfoType != RESPAWN_INFO_TYPE_32) return NULL;
    u8 *info = o->respawnInfo, *first = (u8 *) course_spawns;
    if (info < first || info >= (u8 *) (course_spawns + course_spawn_count)) return NULL;
    return &course_spawns[(info - first) / sizeof(course_spawns[0])];
}

static void build_unload_objects(void) {
    for (int list = 0; list < NUM_OBJ_LISTS; list++) {
        struct ObjectNode *head = &gObjectLists[list];
        for (struct ObjectNode *node = head->next; node != head;) {
            struct Object *o = (struct Object *) node;
            node = node->next;
            if (build_spawn_of(o)) unload_object(o);
        }
    }
}

/* The level's own objects, made again (and not those its script gave it) */
static void build_load_objects(void) {
    struct SpawnInfo *last = &course_spawns[course_spawn_count - 1], *from_script = last->next;
    last->next = NULL;
    spawn_objects_from_info(0, course_spawns);
    last->next = from_script;
}

/* The level as it's now been built, in the game (its mesh is made already: course_edit.c) */
static void build_show(void) {
    build_unload_objects();
    course_make_dl();
    course_make_collision();
    load_area_terrain(gCurrAreaIndex, course_collision, NULL, NULL);
    /* (the moving ground's was in the same memory: it's loaded again in the next step) */
    clear_spatial_partition(&gDynamicSurfacePartition[0][0]);
    course_make_objects(gCurrentArea);
    build_load_objects();
    unity_skip_interpolation();
}

static void build_save(void) {
    char folder[1200];
    course_folder(folder, sizeof(folder));
    build.unsaved = !course_level_save(folder, &course_level);
}

/* Everything in the level where it was built: the enemies, held in the air where there's no ground (course_step) */
static void build_hold_still(void) {
    /* (the options menu's Bring Mario back lets go of him) */
    if (sm64unity_carry_mode() == 0) sm64unity_carry(1, build.held_at[0], build.held_at[1], build.held_at[2], 0.f, 0.f, 0.f);
    struct Object *head = (struct Object *) &gObjectLists[OBJ_LIST_PUSHABLE];
    for (struct Object *o = (struct Object *) head->header.next; o != head; o = (struct Object *) o->header.next) {
        struct SpawnInfo *spawn = build_spawn_of(o);
        if (!spawn) continue;
        o->oPosX = spawn->startPos[0];
        o->oPosY = spawn->startPos[1];
        o->oPosZ = 0.f;
        o->oVelY = o->oForwardVel = 0.f;
        o->oAction = GOOMBA_ACT_JUMP; /* (the one in which it neither walks nor makes a sound) */
        o->oMoveAngleYaw = o->oGoombaTargetYaw = COURSE_LEFT;
    }
}

static int build_begin(void) {
    float state[8];
    if (!course_here() || sm64unity_mario(state) != 2 || sm64unity_carry_mode() != 0 || unity_room_depth) return 0;
    sm64unity_object_release(0.f, 0.f, 0.f);
    if (!sm64unity_carry(1, state[0], state[1], 0.f, 0.f, 0.f, 0.f)) return 0;
    vec3f_set(build.held_at, state[0], state[1], 0.f);
    course_edit_begin(&build.edit, &course_level, &course_mesh);
    build.on = 1;
    build.unsaved = 0;
    course_begin(); /* (not cleared, nor timed, as it is now) */
    build_show();
    return 1;
}

static void build_end(void) {
    struct MarioState *m = gMarioState;
    if (course_edit_release(&build.edit)) build_save();
    build.on = 0;
    if (!course_here() || !m || !m->marioObj) return;
    build_show();
    course_begin();
    m->health = BUILD_FULL_HEALTH;
    m->hurtCounter = 0;
    if (sm64unity_carry_mode() != 1) return;
    struct Surface *floor;
    float x = m->pos[0], y = m->pos[1];
    /* (the ground under him, or over him if he's been built in) */
    int ground = find_floor(x, y, 0.f, &floor) >= COURSE_FALL_Y || find_floor(x, y + COURSE_ROWS_MOST * COURSE_CELL, 0.f, &floor) >= COURSE_FALL_Y;
    if (ground && sm64unity_put_down(x, y, 0.f)) return;
    sm64unity_carry(0, x, y, 0.f, 0.f, 0.f, 0.f);
    course_start_from_checkpoint(m);
}

/* (another area, or this one loaded again: course_open) */
static void build_left(void) { build.on = 0; }

/* Can the level be built on: is it the side course? */
EXPORT int sm64unity_build_can(void) { return course_here(); }
/* Building or not. Returns whether it is: it begins once Mario can be held still (not in a pipe, nor in a hand) */
EXPORT int sm64unity_build(int on) {
    if (build.on && !course_here()) build.on = 0;
    if (on && !build.on) build_begin();
    if (!on && build.on) build_end();
    return build.on;
}
/* The level's cells, the lowest row first, `stride` from one row to the next; its left side, and how many across and up */
EXPORT const char *sm64unity_build_cells(float *left, int *columns, int *rows, int *stride) {
    *stride = COURSE_COLUMNS_MOST;
    *left = course_level_x(&course_level, 0);
    *columns = course_level.width;
    *rows = COURSE_ROWS_MOST;
    return course_level.cells[0];
}
/* A stroke, as course_edit.h has them: `brush` is the level file's character, 0 for none, '.' the eraser */
EXPORT int sm64unity_build_press(int brush, int column, int row) {
    if (!building() || !course_edit_press(&build.edit, (char) brush, column, row)) return 0;
    if (build.edit.stroke == COURSE_STROKE_PAINT) build_show();
    return 1;
}
EXPORT void sm64unity_build_take(int piece) {
    if (building()) course_edit_take(&build.edit, (char) piece);
}
EXPORT void sm64unity_build_drag(int inside, int column, int row) {
    if (building() && course_edit_drag(&build.edit, inside, column, row)) build_show();
}
EXPORT void sm64unity_build_release(void) {
    if (building() && course_edit_release(&build.edit)) build_save();
}
EXPORT int sm64unity_build_undo(void) {
    if (!building() || !course_edit_undo(&build.edit)) return 0;
    build_show();
    build_save();
    return 1;
}
/* Couldn't the last stroke be saved? */
EXPORT int sm64unity_build_unsaved(void) { return build.unsaved; }
