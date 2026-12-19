/* The side course (Castle Grounds' area 3): its level, from a text file as Mario goes in (course_level.h), and its
 * rules. Included after unity_stage.inc.h (in surface_load.c).
 *
 * - The levels are the .txt files in the save folder's courses folder, then Ridgeway, built in. Clear one and go
 *   in again for the next; one just put there, or changed, comes first.
 * - Mario keeps to the line z = 0: the stick's left and right are the course's, and he faces one or the other.
 * - The game's camera looks at it from the side, and stands back while he's in the air, so that the ground he
 *   left and the ground ahead stay in view (course_camera).
 * - Fallen off, he's back at the last checkpoint he reached, a wedge of health the less.
 * - Past the flag, the course is cleared: its jingle, and his time on the HUD. */
#include "game/camera.h"
#include "pc/course_level.h"
#include "pc/cliopts.h"
#include "model_ids.h"
extern void play_course_clear(void); /* (audio/external.c) */

#define COURSE_AREA 3
#define COURSE_FALL_Y -700.f
#define COURSE_FALL_HURT 4 /* (quarters of a wedge) */
#define COURSE_RIGHT 0x4000
#define COURSE_LEFT (-0x4000)
#define COURSE_STICK_MOST 64.f
#define COURSE_WALK_MOST 32.f
#define COURSE_TURN_AT_ONCE 16.f /* (faster than this, the game's own skidding turn) */
#define COURSE_CAMERA_AWAY 1500.f
#define COURSE_CAMERA_AWAY_IN_AIR 2400.f
#define COURSE_CAMERA_RISE 0.22f /* (its height over what it looks at, for each unit away) */
#define COURSE_CAMERA_LOOK_UP 150.f
#define COURSE_CAMERA_HEADROOM 600.f /* (how far over the ground he left he can be before it follows him up) */
#define COURSE_CAMERA_HOLD 12 /* (steps it stays back after he lands, so jump after jump doesn't pump it) */
#define COURSE_CAMERA_EASE_OUT 0.3f
#define COURSE_CAMERA_EASE_IN 0.08f
#define COURSE_CAMERA_EASE_HEIGHT 0.2f
#define COURSE_STEPS_A_SECOND 30
#define COURSE_TITLE_STEPS 90
#define COURSE_OBJECTS_MOST 200
#define COURSE_QUADS_A_LOAD 8 /* (32 vertices, what one gsSPVertex loads) */
#define COURSE_EDGE 8000
#define COURSE_UNDER_Y -6000
#define COURSE_COIN_LIFT 40

static struct {
    int checkpoint;
    int steps;
    int cleared;
    int falls;
    int shown; /* (steps the level's title has been up) */
    struct {
        int placed; /* (0: the next view is cut to, not eased to) */
        int hold;
        float away;
        float ground; /* (the height he last stood at) */
        float height; /* (what it looks at, eased) */
    } camera;
} course;

static struct CourseLevel course_level;
static struct CourseMesh course_mesh;
static int course_number, course_file_failed;
static struct SpawnInfo course_spawns[COURSE_OBJECTS_MOST];
static int course_spawn_count;
static Vtx course_vertices[COURSE_QUADS_MOST * 4];
Gfx course_dl[COURSE_QUADS_MOST * 2 + 16];
/* (nothing yet as the castle's script runs, which copies it: course_open gives the area the level's own) */
Collision course_collision[(COURSE_SOLIDS_MOST + 1) * (4 * 3 + 2 * 3) + 8] = { COL_END() };

const struct CourseLevel *course_current(void) { return &course_level; }
int course_level_number(void) { return course_number; }
int course_level_failed(void) { return course_file_failed; }

static int course_here(void) { return gCurrLevelNum == LEVEL_CASTLE_GROUNDS && gCurrAreaIndex == COURSE_AREA; }
int course_cleared(void) { return course.cleared; }
int course_falls(void) { return course.falls; }
int course_checkpoint(void) { return course.checkpoint; }

/* Right or left, whichever `yaw` is nearer to */
static s16 course_way(s16 yaw) { return sins(yaw) >= 0.f ? COURSE_RIGHT : COURSE_LEFT; }

extern int unity_mario_held(void); /* (unity_mr.c) */
/* Does Mario play by the course's rules now? (Not held, nor out in the room, nor in a pipe) */
static int course_rules(struct MarioState *m) {
    return course_here() && m == gMarioState && !unity_room_depth && !unity_mario_held()
        && (m->action & ACT_GROUP_MASK) != ACT_GROUP_CUTSCENE;
}

/* Put down in the course by a hand (sm64unity_put_down): on its line, and not on what's below it */
void course_put_down(float *z, float *lowest) {
    if (!course_here()) return;
    *z = 0.f;
    *lowest = COURSE_FALL_Y;
}

/* As Mario's step begins, the stick just read (update_mario_joystick_inputs) */
void course_steer(struct MarioState *m) {
    if (!course_rules(m)) return;
    float tilt = m->controller->stickX / COURSE_STICK_MOST;
    m->pos[2] = m->vel[2] = m->slideVelZ = 0.f;
    m->faceAngle[1] = course_way(m->faceAngle[1]);
    m->intendedMag = COURSE_WALK_MOST * tilt * tilt;
    if (m->intendedMag == 0.f) {
        m->intendedYaw = m->faceAngle[1];
        return;
    }
    m->intendedYaw = tilt > 0.f ? COURSE_RIGHT : COURSE_LEFT;
    if (m->action == ACT_WALKING && m->forwardVel < COURSE_TURN_AT_ONCE) m->faceAngle[1] = m->intendedYaw;
}

/* The height the camera goes by: the ground he left, not his jump, unless he falls below it or goes far above it */
static float course_camera_ground(float left, float y) {
    if (y < left) return y;
    if (y > left + COURSE_CAMERA_HEADROOM) return y - COURSE_CAMERA_HEADROOM;
    return left;
}

/* Part of the way from `from` to `to` */
static float course_ease(float from, float to, float part) { return from + (to - from) * part; }

/* A step of the camera's distance and height */
static void course_camera_step(struct MarioState *m) {
    int in_air = (m->action & ACT_FLAG_AIR) != 0;
    if (in_air) course.camera.hold = COURSE_CAMERA_HOLD;
    else if (course.camera.hold > 0) course.camera.hold--;
    if (!in_air || !course.camera.placed) course.camera.ground = m->pos[1];

    int stand_back = course.camera.hold > 0;
    float away = stand_back ? COURSE_CAMERA_AWAY_IN_AIR : COURSE_CAMERA_AWAY;
    float height = course_camera_ground(course.camera.ground, m->pos[1]) + COURSE_CAMERA_LOOK_UP;
    if (height < 0.f) height = 0.f; /* (it doesn't follow him down a gap) */
    if (!course.camera.placed) {
        course.camera.placed = 1;
        course.camera.away = away;
        course.camera.height = height;
        return;
    }
    course.camera.away = course_ease(course.camera.away, away, stand_back ? COURSE_CAMERA_EASE_OUT : COURSE_CAMERA_EASE_IN);
    course.camera.height = course_ease(course.camera.height, height, COURSE_CAMERA_EASE_HEIGHT);
}

/* After the game's own camera has worked out its view (update_camera) */
void course_camera(struct Camera *c) {
    if (!course_here() || !gMarioState || c->cutscene != 0) return;
    course_camera_step(gMarioState);
    Vec3f focus = { gMarioState->pos[0], course.camera.height, 0.f };
    Vec3f eye = { focus[0], focus[1] + course.camera.away * COURSE_CAMERA_RISE, course.camera.away };
    vec3f_copy(c->focus, focus);
    vec3f_copy(c->pos, eye);
    vec3f_copy(gLakituState.focus, focus);
    vec3f_copy(gLakituState.pos, eye);
    vec3f_copy(gLakituState.curFocus, focus);
    vec3f_copy(gLakituState.curPos, eye);
    vec3f_copy(gLakituState.goalFocus, focus);
    vec3f_copy(gLakituState.goalPos, eye);
    c->yaw = c->nextYaw = gLakituState.yaw = gLakituState.nextYaw = 0;
}

/* The mesh's display list */
static void course_make_dl(void) {
    Gfx *g = course_dl;
    gDPPipeSync(g++);
    gSPClearGeometryMode(g++, G_LIGHTING);
    gSPTexture(g++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(g++, G_CC_SHADE, G_CC_SHADE);
    for (int i = 0; i < course_mesh.quad_count; i++) {
        const struct CourseQuad *quad = &course_mesh.quads[i];
        for (int k = 0; k < 4; k++) {
            Vtx vertex = { { { quad->at[k][0], quad->at[k][1], quad->at[k][2] }, 0, { 0, 0 },
                             { quad->color[k][0], quad->color[k][1], quad->color[k][2], 255 } } };
            course_vertices[i * 4 + k] = vertex;
        }
        int in_load = i % COURSE_QUADS_A_LOAD;
        if (in_load == 0) {
            int left = course_mesh.quad_count - i;
            int count = left < COURSE_QUADS_A_LOAD ? left : COURSE_QUADS_A_LOAD;
            gSPVertex(g++, course_vertices + i * 4, count * 4, 0);
        }
        int v = in_load * 4;
        gSP2Triangles(g++, v, v + 1, v + 2, 0, v, v + 2, v + 3, 0);
    }
    gDPPipeSync(g++);
    gSPSetGeometryMode(g++, G_LIGHTING);
    gSPEndDisplayList(g++);
}

/* Its collision, and a floor far under it to fall towards */
static void course_make_collision(void) {
    static const s16 under[4][3] = {
        { -COURSE_EDGE, COURSE_UNDER_Y, COURSE_EDGE }, { COURSE_EDGE, COURSE_UNDER_Y, COURSE_EDGE },
        { COURSE_EDGE, COURSE_UNDER_Y, -COURSE_EDGE }, { -COURSE_EDGE, COURSE_UNDER_Y, -COURSE_EDGE },
    };
    int quads = course_mesh.solid_count + 1;
    Collision *c = course_collision;
    *c++ = COL_INIT();
    *c++ = quads * 4;
    for (int i = 0; i < quads; i++) {
        const void *points = i < course_mesh.solid_count ? course_mesh.solids[i] : under;
        bcopy(points, c, sizeof(under));
        c += 4 * 3;
    }
    *c++ = SURFACE_DEFAULT;
    *c++ = quads * 2;
    for (int v = 0; v < quads * 4; v += 4) {
        const Collision two[] = { COL_TRI(v, v + 1, v + 2), COL_TRI(v, v + 2, v + 3) };
        bcopy(two, c, sizeof(two));
        c += 2 * 3;
    }
    *c++ = COL_TRI_STOP();
    *c++ = COL_END();
}

static int course_place(struct SpawnInfo *spawn, char kind) {
    bzero(spawn, sizeof(*spawn));
    switch (kind) {
        case 'S':
        case 'E':
            spawn->unk18 = gLoadedGraphNodes[MODEL_CASTLE_GROUNDS_WARP_PIPE];
            spawn->behaviorScript = (void *) bhvWarpPipe;
            spawn->behaviorArg = kind == 'S' ? 0x000A0000 : 0x000B0000; /* (its warp node) */
            spawn->startAngle[1] = kind == 'S' ? COURSE_RIGHT : COURSE_LEFT;
            return 1;
        case 'o':
            spawn->unk18 = gLoadedGraphNodes[MODEL_YELLOW_COIN];
            spawn->behaviorScript = (void *) bhvYellowCoin;
            spawn->startPos[1] = COURSE_COIN_LIFT;
            return 1;
        case 'g':
            spawn->unk18 = gLoadedGraphNodes[MODEL_GOOMBA];
            spawn->behaviorScript = (void *) bhvGoomba;
            return 1;
        default:
            return 0;
    }
}

/* Its objects, before those the area's script gave it (course_spawns stays the same list's start from one level to the
 * next, until the script runs again) */
static void course_make_objects(struct Area *area) {
    static struct SpawnInfo *from_script;
    int count = 0;
    if (area->objectSpawnInfos != course_spawns) from_script = area->objectSpawnInfos;
    for (int row = 0; row < course_level.height; row++) {
        for (int column = 0; column < course_level.width && count < COURSE_OBJECTS_MOST; column++) {
            struct SpawnInfo *spawn = &course_spawns[count];
            if (!course_place(spawn, course_level.cells[row][column])) continue;
            spawn->startPos[0] = course_level_x(&course_level, column) + COURSE_CELL / 2;
            spawn->startPos[1] += row * COURSE_CELL;
            spawn->areaIndex = spawn->activeAreaIndex = COURSE_AREA;
            spawn->next = spawn + 1;
            count++;
        }
    }
    course_spawns[count - 1].next = from_script; /* (a level has two pipes at least) */
    course_spawn_count = count;
    area->objectSpawnInfos = course_spawns;
}

static void course_folder(char *folder, int size) { snprintf(folder, size, "%s/courses", gCLIOpts.SavePath); }

static void build_left(void); /* (unity_build.inc.h) */
/* As an area of the level is loaded, before anything is read of it (load_area) */
void course_open(struct Area *area) {
    char folder[1200];
    build_left();
    if (gCurrLevelNum != LEVEL_CASTLE_GROUNDS || area->index != COURSE_AREA) return;
    course_folder(folder, sizeof(folder));
    course_number = course_level_open(folder, course.cleared, &course_level, &course_mesh, &course_file_failed);
    course_make_dl();
    course_make_collision();
    area->terrainData = course_collision;
    course_make_objects(area);
}

static void course_start_from_checkpoint(struct MarioState *m) {
    const s16 *at = course_level.checkpoints[course.checkpoint];
    vec3f_set(m->pos, at[0], at[1] + 300.f, 0.f);
    vec3f_set(m->vel, 0.f, 0.f, 0.f);
    vec3s_set(m->faceAngle, 0, COURSE_RIGHT, 0);
    set_mario_action(m, ACT_FREEFALL, 0);
    mario_set_forward_vel(m, 0.f);
    m->peakHeight = m->pos[1];
    vec3f_copy(m->marioObj->header.gfx.pos, m->pos);
    unity_skip_interpolation();
    course.camera.placed = 0;
}

static void course_respawn(struct MarioState *m) {
    course_start_from_checkpoint(m);
    m->hurtCounter += COURSE_FALL_HURT;
    course.falls++;
}

/* The enemies keep to the line too */
static void course_line_up(void) {
    const BehaviorScript *goomba = segmented_to_virtual(bhvGoomba);
    struct Object *head = (struct Object *) &gObjectLists[OBJ_LIST_PUSHABLE];
    for (struct Object *o = (struct Object *) head->header.next; o != head; o = (struct Object *) o->header.next) {
        if (o->behavior != goomba) continue;
        o->oPosZ = o->oHomeZ = 0.f;
        o->oMoveAngleYaw = course_way(o->oMoveAngleYaw);
    }
}

void course_begin(void) { bzero(&course, sizeof(course)); }

static int building(void); /* (unity_build.inc.h) */
static void build_hold_still(void);
/* Each step, before Mario's own (bhvCourse, in the spawner list) */
void course_step(void) {
    struct MarioState *m = gMarioState;
    if (building()) { build_hold_still(); return; }
    if (!m || !m->marioObj || !course_rules(m)) return;
    course_line_up();
    if (course.shown < COURSE_TITLE_STEPS) course.shown++;
    if (m->pos[1] < COURSE_FALL_Y) course_respawn(m);
    int on_ground = !(m->action & ACT_FLAG_AIR);
    int next = course.checkpoint + 1;
    if (on_ground && next < course_level.checkpoint_count && m->pos[0] >= course_level.checkpoints[next][0]) course.checkpoint = next;
    if (course.cleared) return;
    course.steps++;
    if (m->pos[0] < course_level.finish_x) return;
    course.cleared = 1;
    play_course_clear();
}

/* With the rest of the HUD (hud.c) */
void course_hud(void) {
    if (!course_here()) return;
    if (course.shown < COURSE_TITLE_STEPS) {
        print_text_fmt_int(110, 150, "COURSE %d", course_number);
        if (course_file_failed) print_text_centered(160, 125, "BAD COURSE FILE");
    }
    if (!course.cleared) return;
    print_text_centered(160, 150, "COURSE CLEAR");
    print_text_fmt_int(120, 125, "TIME %d", course.steps / COURSE_STEPS_A_SECOND);
}
