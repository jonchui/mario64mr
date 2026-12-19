/* Bumper rails (the Cheats menu's switch, off by default): a rail along every edge of the level's ground with a drop
 * beyond it that kills: a bottomless pit, lava, quicksand that swallows him, a side course's gap. Included after
 * unity_course.inc.h (in surface_load.c).
 *
 * - On the ground Mario can't go over one: he's kept from it, and slides along it (unity_rails_keep, from each quarter
 *   step in mario_step.c). Nor can he in the air as he comes down low over the ground by it, or is knocked back.
 * - He jumps over one as if it weren't there.
 * - What stops him is the ground under where he's going, not the rails drawn, so moving platforms have them too, unseen.
 * - They're drawn along the level's own ground, but where something (a bridge, a platform) is by the edge now. */
#include "engine/graph_node.h"
#include "game/mario.h"
#include "pc/unity_options.h"

#define RAILS_MOST 4000
#define RAIL_LENGTH 200.f       /* (a piece's, at most: each is red or white) */
#define RAIL_CLEARED 80.f       /* (this far over the ground, he's jumping it) */
#define RAIL_FEEL 40.f          /* (how far round him the edge's direction is felt for) */
#define RAIL_FEEL_WAYS 16
#define RAIL_PUSHED_MOST 150.f   /* (the furthest something can have pushed him in a step) */
#define RAIL_BEYOND 25.f        /* (how far past an edge the drop is looked for) */
#define RAIL_OUT 10.f           /* (how far past the edge it stands, its thickness, and its bottom and top) */
#define RAIL_THICK 16.f
#define RAIL_BOTTOM 12.f
#define RAIL_TOP 50.f
#define RAIL_STEEPEST 0.3f      /* (ground steeper than this, by its normal's y, has none) */
#define RAIL_VERTICES 8
#define RAILS_LOOKED_AT 200     /* (a frame: whether something's by them now) */

static struct Rail {
    float middle[3], out[2]; /* (on the edge; and the level way over it) */
    int shown;
} rails[RAILS_MOST];
static Vtx rail_vertices[RAILS_MOST * RAIL_VERTICES];
static Gfx rails_dl[RAILS_MOST * 3 + 16];
static int rail_count, rails_next, rails_made;
/* Where a step of his own last left Mario by the rails' rules; not once he's over one */
static struct { int known; float x, z; } rail_safe;

int unity_rails_shown(void) {
    int shown = 0;
    for (int i = 0; i < rail_count; i++) shown += rails[i].shown;
    return shown;
}

static int rails_on(void) { return unity_hand_cheat(UNITY_HAND_RAILS) && !unity_room_depth; }

/* Does this ground kill who falls on it? */
static int rail_deadly_type(s16 type, int riding_shell) {
    switch (type) {
        case SURFACE_DEATH_PLANE:
        case SURFACE_VERTICAL_WIND:
        case SURFACE_INSTANT_QUICKSAND:
        case SURFACE_INSTANT_MOVING_QUICKSAND:
            return TRUE;
        case SURFACE_BURNING:
            return !riding_shell;
        default:
            return FALSE;
    }
}

/* Is it death to be let go of here? (Not over water, nor over nothing at all, where the game lets nobody go) */
static int rail_deadly_at(float x, float y, float z, int riding_shell) {
    struct Surface *floor;
    float height = find_floor(x, y, z, &floor);
    if (!floor || find_water_level(x, z) > height) return FALSE;
    return rail_deadly_type(floor->type, riding_shell) || (course_here() && height < COURSE_FALL_Y);
}

/* The way back from the drop round a point, level and 1 long: 0 if it's felt all round, or not at all */
static int rail_way_back(const float *at, int riding_shell, float *way_x, float *way_z) {
    float x = 0.f, z = 0.f;
    for (int i = 0; i < RAIL_FEEL_WAYS; i++) {
        s16 yaw = i * (0x10000 / RAIL_FEEL_WAYS);
        if (rail_deadly_at(at[0] + RAIL_FEEL * sins(yaw), at[1], at[2] + RAIL_FEEL * coss(yaw), riding_shell)) {
            x -= sins(yaw);
            z -= coss(yaw);
        }
    }
    float length = sqrtf(x * x + z * z);
    if (length < 0.1f) return FALSE;
    *way_x = x / length;
    *way_z = z / length;
    return TRUE;
}

/* Is he low enough over the ground for a rail to stop him, and not jumping? (Having walked off a ledge onto a lower
 * one, at any height) */
static int rail_reaches(struct MarioState *m) {
    struct Surface *floor;
    if (!(m->action & ACT_FLAG_AIR) || m->action == ACT_FREEFALL) return TRUE;
    if (m->vel[1] > 0.f && !(m->action & ACT_FLAG_INVULNERABLE)) return FALSE; /* (that flag: knocked back) */
    return m->pos[1] - find_floor(m->pos[0], m->pos[1], m->pos[2], &floor) < RAIL_CLEARED;
}

/* Pushed over a rail by something (a sign he walks into), not by a step of his own: where he was before */
static int rail_pushed_from(struct MarioState *m, float *x, float *z) {
    if (!rail_safe.known) return FALSE;
    *x = rail_safe.x;
    *z = rail_safe.z;
    return fabsf(*x - m->pos[0]) < RAIL_PUSHED_MOST && fabsf(*z - m->pos[2]) < RAIL_PUSHED_MOST;
}

/* `next`, kept from an edge with a drop: what's left of the step goes along the edge. 0: he's over it */
static int rail_keep(struct MarioState *m, Vec3f next) {
    int shell = (m->action & ACT_FLAG_RIDING_SHELL) != 0;
    float back_x, back_z;
    if (!rail_deadly_at(next[0], next[1], next[2], shell)) return TRUE;
    if (!rail_reaches(m)) return FALSE;
    if (rail_deadly_at(m->pos[0], m->pos[1], m->pos[2], shell)) return rail_pushed_from(m, &next[0], &next[2]);
    float go_x = next[0] - m->pos[0], go_z = next[2] - m->pos[2];
    next[0] = m->pos[0];
    next[2] = m->pos[2];
    if (!rail_way_back(m->pos, shell, &back_x, &back_z)) return TRUE;
    float over = go_x * back_x + go_z * back_z;
    if (over > 0.f) return TRUE;
    float x = m->pos[0] + go_x - over * back_x, z = m->pos[2] + go_z - over * back_z;
    if (rail_deadly_at(x, next[1], z, shell)) return TRUE;
    next[0] = x;
    next[2] = z;
    return TRUE;
}

/* A quarter step about to take him to `next` */
void unity_rails_keep(struct MarioState *m, Vec3f next) {
    if (!rails_on()) return;
    if (m != gMarioState) { rail_keep(m, next); return; } /* (an extra Mario: unity_marios.inc.h) */
    rail_safe.known = rail_keep(m, next);
    rail_safe.x = next[0];
    rail_safe.z = next[2];
}

/* Is he by a rail? (There he doesn't climb down over the ledge: check_ledge_climb_down) */
int unity_rails_by(struct MarioState *m) {
    float back_x, back_z;
    return rails_on() && rail_way_back(m->pos, FALSE, &back_x, &back_z);
}

/* Is there a drop past this rail now, and no wall? */
static int rail_needed(const struct Rail *rail) {
    float x = rail->middle[0] + rail->out[0] * RAIL_BEYOND, z = rail->middle[2] + rail->out[1] * RAIL_BEYOND;
    float wall_x = x, wall_y = rail->middle[1], wall_z = z;
    return rail_deadly_at(x, rail->middle[1], z, FALSE) && !f32_find_wall_collision(&wall_x, &wall_y, &wall_z, 60.f, 40.f);
}

/* The corner of a rail's piece: `out` past the edge, `up` over it */
static void rail_vertex(Vtx *vertex, const float *on_edge, const float *way_out, float out, float up, int red, int lit) {
    Vtx made = { { { on_edge[0] + way_out[0] * out, on_edge[1] + up, on_edge[2] + way_out[1] * out }, 0, { 0, 0 },
                   { lit ? 255 : 215, red ? (lit ? 70 : 35) : (lit ? 255 : 215), red ? (lit ? 60 : 30) : (lit ? 255 : 215), 255 } } };
    *vertex = made;
}

/* A piece along the edge from a to b: its side, then its top */
static void rail_add(const float *a, const float *b, const float *out, int red) {
    struct Surface *floor;
    if (rail_count == RAILS_MOST) return;
    struct Rail *rail = &rails[rail_count];
    for (int i = 0; i < 3; i++) rail->middle[i] = (a[i] + b[i]) / 2;
    rail->out[0] = out[0];
    rail->out[1] = out[1];
    /* (ground with other ground over it has no edge there to fall off) */
    float inside = find_floor(rail->middle[0] - out[0] * 5.f, rail->middle[1] + 20.f, rail->middle[2] - out[1] * 5.f, &floor);
    if (!floor || fabsf(inside - rail->middle[1]) > 20.f || find_water_level(rail->middle[0], rail->middle[2]) > inside) return;
    if (!rail_needed(rail)) return;
    rail->shown = TRUE;
    Vtx *v = &rail_vertices[rail_count * RAIL_VERTICES];
    rail_vertex(v, a, out, RAIL_OUT, RAIL_BOTTOM, red, FALSE);
    rail_vertex(v + 1, b, out, RAIL_OUT, RAIL_BOTTOM, red, FALSE);
    rail_vertex(v + 2, b, out, RAIL_OUT, RAIL_TOP, red, FALSE);
    rail_vertex(v + 3, a, out, RAIL_OUT, RAIL_TOP, red, FALSE);
    rail_vertex(v + 4, a, out, RAIL_OUT, RAIL_TOP, red, TRUE);
    rail_vertex(v + 5, b, out, RAIL_OUT, RAIL_TOP, red, TRUE);
    rail_vertex(v + 6, b, out, RAIL_OUT + RAIL_THICK, RAIL_TOP, red, TRUE);
    rail_vertex(v + 7, a, out, RAIL_OUT + RAIL_THICK, RAIL_TOP, red, TRUE);
    rail_count++;
}

/* Along the side of a piece of ground from a to b, the ground itself on `inner`'s side of it */
static void rails_along(const s16 *a, const s16 *b, const s16 *inner) {
    float along_x = b[0] - a[0], along_z = b[2] - a[2], length = sqrtf(along_x * along_x + along_z * along_z);
    if (length < 1.f) return;
    float out[2] = { along_z / length, -along_x / length };
    if ((inner[0] - a[0]) * out[0] + (inner[2] - a[2]) * out[1] > 0.f) { out[0] = -out[0]; out[1] = -out[1]; }
    if (course_here() && fabsf(out[0]) < 0.5f) return; /* (its front and back, which he never goes near) */
    int pieces = ceilf(length / RAIL_LENGTH);
    for (int i = 0; i < pieces; i++) {
        float from[3], to[3];
        for (int k = 0; k < 3; k++) {
            from[k] = a[k] + (b[k] - a[k]) * (float) i / pieces;
            to[k] = a[k] + (b[k] - a[k]) * (float) (i + 1) / pieces;
        }
        rail_add(from, to, out, i % 2 == 0);
    }
}

/* The level's, from its ground */
static void rails_make(void) {
    rail_count = rails_next = 0;
    rails_made = TRUE;
    for (int i = 0; i < gNumStaticSurfaces; i++) {
        struct Surface *s = &sSurfacePool[i];
        if (s->normal.y < RAIL_STEEPEST || s->type == SURFACE_CAMERA_BOUNDARY || rail_deadly_type(s->type, FALSE)) continue;
        if (course_here() && s->lowerY < COURSE_FALL_Y) continue;
        rails_along(s->vertex1, s->vertex2, s->vertex3);
        rails_along(s->vertex2, s->vertex3, s->vertex1);
        rails_along(s->vertex3, s->vertex1, s->vertex2);
    }
}

/* Another level's ground is loaded (load_area_terrain) */
void unity_rails_level(void) { rails_made = FALSE; rail_count = 0; rail_safe.known = FALSE; }

/* As the level is drawn (geo_process_camera): the rails' display list, NULL for none */
Gfx *unity_rails_draw(void) {
    if (!rails_on()) return NULL;
    if (!rails_made) rails_make();
    if (!rail_count) return NULL;
    for (int i = 0; i < RAILS_LOOKED_AT && i < rail_count; i++) {
        rails_next = (rails_next + 1) % rail_count;
        rails[rails_next].shown = rail_needed(&rails[rails_next]);
    }
    Gfx *g = rails_dl;
    gDPPipeSync(g++);
    gSPClearGeometryMode(g++, G_LIGHTING | G_CULL_BACK);
    gSPTexture(g++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF);
    gDPSetCombineMode(g++, G_CC_SHADE, G_CC_SHADE);
    for (int i = 0; i < rail_count; i++) {
        if (!rails[i].shown) continue;
        gSPVertex(g++, &rail_vertices[i * RAIL_VERTICES], RAIL_VERTICES, 0);
        gSP2Triangles(g++, 0, 1, 2, 0, 0, 2, 3, 0);
        gSP2Triangles(g++, 4, 5, 6, 0, 4, 6, 7, 0);
    }
    gDPPipeSync(g++);
    gSPSetGeometryMode(g++, G_LIGHTING | G_CULL_BACK);
    gSPEndDisplayList(g++);
    return rails_dl;
}
