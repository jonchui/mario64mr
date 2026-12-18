/* The side course (Castle Grounds' area 3: course_gen.py, course/ridgeway.txt): its rules. Included after
 * unity_stage.inc.h (in surface_load.c).
 *
 * - Mario keeps to the line z = 0: the stick's left and right are the course's, and he faces one or the other.
 * - The game's camera looks at it from the side (course_camera).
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
#define COURSE_CAMERA_UP 330.f
#define COURSE_CAMERA_LOOK_UP 150.f
#define COURSE_STEPS_A_SECOND 30

static struct {
    int checkpoint;
    int steps;
    int cleared;
    int falls;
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

/* After the game's own camera has worked out its view (update_camera) */
void course_camera(struct Camera *c) {
    if (!course_here() || !gMarioState || c->cutscene != 0) return;
    Vec3f focus = { gMarioState->pos[0], gMarioState->pos[1] + COURSE_CAMERA_LOOK_UP, 0.f };
    if (focus[1] < 0.f) focus[1] = 0.f; /* (it doesn't follow him down a gap) */
    Vec3f eye = { focus[0], focus[1] + COURSE_CAMERA_UP, COURSE_CAMERA_AWAY };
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
