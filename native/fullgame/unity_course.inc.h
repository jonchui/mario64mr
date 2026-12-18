/* The side course (Castle Grounds' area 3: course_gen.py, course/ridgeway.txt): its rules. Included after
 * unity_stage.inc.h (in surface_load.c).
 *
 * - Mario keeps to the line z = 0: the stick's left and right are the course's, and he faces one or the other.
 * - The game's camera looks at it from the side, and stands back while he's in the air, so that the ground he
 *   left and the ground ahead stay in view (course_camera).
 * - Fallen off, he's back at the last checkpoint he reached, a wedge of health the less.
 * - Past the flag, the course is cleared: its jingle, and his time on the HUD. */
#include "game/camera.h"
#include "pc/course_facts.inc.h"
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

static struct {
    int checkpoint;
    int steps;
    int cleared;
    int falls;
    struct {
        int placed; /* (0: the next view is cut to, not eased to) */
        int hold;
        float away;
        float ground; /* (the height he last stood at) */
        float height; /* (what it looks at, eased) */
    } camera;
} course;

static int course_here(void) { return gCurrLevelNum == LEVEL_CASTLE_GROUNDS && gCurrAreaIndex == COURSE_AREA; }
int course_cleared(void) { return course.cleared; }
int course_falls(void) { return course.falls; }
int course_checkpoint(void) { return course.checkpoint; }

/* Right or left, whichever `yaw` is nearer to */
static s16 course_way(s16 yaw) { return sins(yaw) >= 0.f ? COURSE_RIGHT : COURSE_LEFT; }

/* Does Mario play by the course's rules now? (Not out in the room, nor in a pipe) */
static int course_rules(struct MarioState *m) {
    return course_here() && m == gMarioState && !unity_room_depth
        && (m->action & ACT_GROUP_MASK) != ACT_GROUP_CUTSCENE;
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

static void course_respawn(struct MarioState *m) {
    const s16 *at = course_checkpoints[course.checkpoint];
    vec3f_set(m->pos, at[0], at[1] + 300.f, 0.f);
    vec3f_set(m->vel, 0.f, 0.f, 0.f);
    vec3s_set(m->faceAngle, 0, COURSE_RIGHT, 0);
    set_mario_action(m, ACT_FREEFALL, 0);
    mario_set_forward_vel(m, 0.f);
    m->peakHeight = m->pos[1];
    m->hurtCounter += COURSE_FALL_HURT;
    vec3f_copy(m->marioObj->header.gfx.pos, m->pos);
    unity_skip_interpolation();
    course.camera.placed = 0;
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

/* Each step, before Mario's own (bhvCourse, in the spawner list) */
void course_step(void) {
    struct MarioState *m = gMarioState;
    if (!m || !m->marioObj || !course_rules(m)) return;
    course_line_up();
    if (m->pos[1] < COURSE_FALL_Y) course_respawn(m);
    int on_ground = !(m->action & ACT_FLAG_AIR);
    int next = course.checkpoint + 1;
    if (on_ground && next < COURSE_CHECKPOINTS && m->pos[0] >= course_checkpoints[next][0]) course.checkpoint = next;
    if (course.cleared) return;
    course.steps++;
    if (m->pos[0] < COURSE_FINISH_X) return;
    course.cleared = 1;
    play_course_clear();
}

/* With the rest of the HUD (hud.c) */
void course_hud(void) {
    if (!course_here() || !course.cleared) return;
    print_text_centered(160, 150, "COURSE CLEAR");
    print_text_fmt_int(120, 125, "TIME %d", course.steps / COURSE_STEPS_A_SECOND);
}
