/* What a pinch can pick up (unity_hands.inc.h, sm64unity_object_grab): everything in the levels that moves of itself,
 * bosses too, and what they throw or push about. Not platforms, nor the cutscenes' own characters.
 *
 * - A part of something (a Wiggler's body, Bowser's tail) picks up the whole of it: its parent.
 * - What has no hitbox of its own to pinch, or far from its size, says how big it is.
 * - Let go of, most go on from there. What moves about a place of its own (its home) takes that along, or it would be
 *   back there at once. A Chain Chomp is back at its post: it's chained to it.
 * - Held over no ground at all, where nothing in the game ever is, it's kept from doing anything: much of its own
 *   code reads the ground under it without looking if there is any. So is what takes its home along: a shark swims
 *   round its home, and held a while would be let go of at another place on the round (unity_creature_kept_still). */

enum {
    CREATURE_PART = 1,       /* picks up its parent */
    CREATURE_HOME = 2,       /* its home goes where it's put down */
    CREATURE_GROUND = 4,     /* its home is the ground under where it's put down */
    CREATURE_BOSS = 8,       /* never lost: over a drop to its death, it's back where it was picked up */
    CREATURE_STAMPS = 16,    /* a Thwomp: put down, it falls */
    CREATURE_LEVEL_ONLY = 32 /* it can't leave the level for your room: it's of several parts, or solid to stand on */
};
struct UnityCreature {
    const BehaviorScript *behavior;
    float radius, height; /* (0: its hitbox's) */
    int how;
};
static const struct UnityCreature unity_creatures[] = {
    /* bosses */
    { bhvKingBobomb, 0, 0, CREATURE_BOSS | CREATURE_GROUND },
    { bhvWhompKingBoss, 250, 800, CREATURE_BOSS | CREATURE_GROUND | CREATURE_LEVEL_ONLY },
    { bhvBowser, 300, 500, CREATURE_BOSS | CREATURE_LEVEL_ONLY },
    { bhvBowserBodyAnchor, 0, 0, CREATURE_PART },
    { bhvBowserTailAnchor, 0, 0, CREATURE_PART },
    { bhvEyerokHand, 150, 300, CREATURE_BOSS | CREATURE_LEVEL_ONLY }, /* (worked by Eyerok: its parent) */
    { bhvWigglerHead, 0, 0, CREATURE_BOSS | CREATURE_LEVEL_ONLY },
    { bhvWigglerBody, 0, 0, CREATURE_PART },
    { bhvBigBully, 0, 0, CREATURE_BOSS },
    { bhvBigBullyWithMinions, 0, 0, CREATURE_BOSS },
    { bhvBigChillBully, 0, 0, CREATURE_BOSS },
    { bhvGhostHuntBigBoo, 0, 0, CREATURE_BOSS | CREATURE_HOME },
    { bhvBalconyBigBoo, 0, 0, CREATURE_BOSS | CREATURE_HOME },
    { bhvMerryGoRoundBigBoo, 0, 0, CREATURE_BOSS | CREATURE_HOME },
    { bhvMrI, 0, 0, 0 },
    { bhvMrIBody, 0, 0, CREATURE_PART },
    /* enemies */
    { bhvGoomba, 0, 0, 0 }, { bhvKoopa, 0, 0, 0 }, { bhvBobomb, 0, 0, 0 }, { bhvChuckya, 0, 0, 0 }, { bhvHeaveHo, 0, 0, 0 },
    { bhvEnemyLakitu, 0, 0, 0 }, { bhvSpiny, 0, 0, 0 }, { bhvSmallBully, 0, 0, 0 }, { bhvSmallChillBully, 0, 0, 0 },
    { bhvBoo, 0, 0, CREATURE_HOME }, { bhvBooWithCage, 0, 0, CREATURE_HOME }, { bhvGhostHuntBoo, 0, 0, CREATURE_HOME }, { bhvMerryGoRoundBoo, 0, 0, CREATURE_HOME },
    { bhvBooInCastle, 0, 0, CREATURE_HOME }, { bhvPiranhaPlant, 0, 0, 0 }, { bhvFirePiranhaPlant, 0, 0, 0 },
    { bhvPokey, 0, 0, 0 }, { bhvPokeyBodyPart, 0, 0, CREATURE_PART }, { bhvMontyMole, 0, 0, 0 }, { bhvFlyGuy, 0, 0, 0 },
    { bhvSnufit, 0, 0, CREATURE_HOME }, { bhvSwoop, 0, 0, CREATURE_HOME }, { bhvScuttlebug, 0, 0, 0 }, { bhvSkeeter, 0, 0, 0 },
    { bhvSpindrift, 0, 0, 0 }, { bhvMrBlizzard, 0, 0, 0 }, { bhvMoneybag, 0, 0, 0 }, { bhvBulletBill, 0, 0, 0 },
    { bhvChainChomp, 0, 0, 0 }, { bhvChainChompChainPart, 0, 0, CREATURE_PART }, { bhvCirclingAmp, 0, 0, CREATURE_HOME },
    { bhvHomingAmp, 0, 0, CREATURE_HOME }, { bhvFireSpitter, 0, 0, 0 }, { bhvKlepto, 0, 0, 0 }, { bhvMadPiano, 0, 0, 0 },
    { bhvFlyingBookend, 0, 0, 0 }, { bhvHauntedChair, 0, 0, 0 }, { bhvClamShell, 0, 0, 0 },
    { bhvSmallWhomp, 150, 450, CREATURE_GROUND | CREATURE_LEVEL_ONLY }, { bhvThwomp, 200, 400, CREATURE_GROUND | CREATURE_STAMPS | CREATURE_LEVEL_ONLY },
    { bhvThwomp2, 200, 400, CREATURE_GROUND | CREATURE_STAMPS | CREATURE_LEVEL_ONLY },
    { bhvGrindel, 250, 450, CREATURE_GROUND | CREATURE_STAMPS | CREATURE_LEVEL_ONLY }, { bhvHorizontalGrindel, 250, 450, CREATURE_HOME | CREATURE_LEVEL_ONLY },
    /* in the water */
    { bhvUnagi, 150, 150, CREATURE_LEVEL_ONLY }, { bhvUnagiSubobject, 0, 0, CREATURE_PART }, { bhvSushiShark, 0, 0, CREATURE_HOME | CREATURE_LEVEL_ONLY },
    { bhvSushiSharkCollisionChild, 0, 0, CREATURE_PART }, { bhvMantaRay, 200, 100, CREATURE_LEVEL_ONLY }, { bhvDorrie, 400, 300, CREATURE_HOME | CREATURE_LEVEL_ONLY },
    { bhvBub, 0, 0, 0 }, { bhvBubba, 0, 0, 0 }, { bhvFish, 0, 0, 0 }, { bhvBlueFish, 0, 0, 0 },
    /* friends */
    { bhvBobombBuddy, 0, 0, 0 }, { bhvBobombBuddyOpensCannon, 0, 0, 0 }, { bhvToadMessage, 0, 0, 0 }, { bhvYoshi, 0, 0, 0 },
    { bhvMips, 0, 0, 0 }, { bhvUkiki, 0, 0, 0 }, { bhvMacroUkiki, 0, 0, 0 }, { bhvHoot, 0, 0, 0 },
    { bhvPenguinBaby, 0, 0, 0 }, { bhvSmallPenguin, 0, 0, 0 }, { bhvTuxiesMother, 0, 0, 0 }, { bhvRacingPenguin, 0, 0, 0 },
    { bhvSLWalkingPenguin, 200, 500, CREATURE_LEVEL_ONLY }, { bhvBird, 0, 0, 0 }, { bhvButterfly, 0, 0, CREATURE_HOME },
    { bhvTripletButterfly, 0, 0, CREATURE_HOME },
    /* what rolls, floats and is thrown */
    { bhvBowlingBall, 0, 0, 0 }, { bhvFreeBowlingBall, 0, 0, 0 }, { bhvPitBowlingBall, 0, 0, 0 }, { bhvBigBoulder, 0, 0, 0 },
    { bhvSnowmansBottom, 0, 0, 0 }, { bhvBreakableBoxSmall, 0, 0, 0 }, { bhvJumpingBox, 0, 0, 0 }, { bhvWaterBomb, 0, 0, 0 },
};

static const struct UnityCreature *unity_creature(struct Object *o) {
    for (int i = 0; i < (int) (sizeof(unity_creatures) / sizeof(unity_creatures[0])); i++)
        if (o->behavior == segmented_to_virtual(unity_creatures[i].behavior)) return &unity_creatures[i];
    return NULL;
}
/* (the tests': the table, one by one; NULL at its end) */
const BehaviorScript *unity_creature_kind(int i, int *part) {
    if (i >= (int) (sizeof(unity_creatures) / sizeof(unity_creatures[0]))) return NULL;
    *part = (unity_creatures[i].how & CREATURE_PART) != 0;
    return segmented_to_virtual(unity_creatures[i].behavior);
}
static int unity_creature_is(struct Object *o, int how) {
    const struct UnityCreature *c = unity_creature(o);
    return c && (c->how & how);
}

/* What a pinch on this picks up: it, the whole it's a part of, or nothing */
static struct Object *unity_pinched(struct Object *o) {
    if (!unity_object_usable(o)) return NULL;
    const struct UnityCreature *c = unity_creature(o);
    if (c && (c->how & CREATURE_PART)) {
        struct Object *whole = o->parentObj;
        if (!whole || whole == o || !unity_object_usable(whole) || !unity_creature(whole)) return NULL;
        o = whole;
    } else if (!c && !unity_spawned(o)) { /* (what came out of the treasure chest: a power-up box, a shell) */
        return NULL;
    }
    return o == unity_held_obj || o->oHeldState != HELD_FREE || unity_ridden(o) ? NULL : o;
}

/* Its size, to pinch: a cylinder on its bottom */
static void unity_pinch_size(struct Object *o, float *radius, float *height) {
    const struct UnityCreature *c = unity_creature(o);
    *radius = c && c->radius > 0.f ? c->radius : o->hitboxRadius > 40.f ? o->hitboxRadius : 40.f;
    *height = c && c->height > 0.f ? c->height : o->hitboxHeight > 40.f ? o->hitboxHeight : 40.f;
}

/* The object lists they're in. (Of the level's own list, coins, stars and the like, only what came out of the chest) */
static const int unity_creature_lists[] = { OBJ_LIST_PUSHABLE, OBJ_LIST_GENACTOR, OBJ_LIST_DESTRUCTIVE, OBJ_LIST_DEFAULT,
                                            OBJ_LIST_SURFACE, OBJ_LIST_LEVEL, OBJ_LIST_POLELIKE };
#define UNITY_CREATURE_LISTS ((int) (sizeof(unity_creature_lists) / sizeof(unity_creature_lists[0])))

/* What can be pinched now, 4 floats each: its middle and how far it reaches from there (game coordinates). How many.
 * (For the host to tell, in a diorama, a pinch at one from a pinch at the level) */
EXPORT int sm64unity_creatures(float *out, int max) {
    if (!out || max <= 0 || !UNITY_HANDS_CARRY || !gMarioObject || unity_room_depth) return 0;
    int n = 0;
    for (int l = 0; l < UNITY_CREATURE_LISTS; l++) {
        struct ObjectNode *head = &gObjectLists[unity_creature_lists[l]];
        for (struct ObjectNode *node = head->next; node != head && n < max; node = node->next) {
            struct Object *o = (struct Object *) node;
            if (!unity_pinched(o)) continue;
            float radius, height, *v = out + n++ * 4;
            unity_pinch_size(o, &radius, &height);
            v[0] = o->oPosX; v[1] = o->oPosY - o->hitboxDownOffset + height / 2; v[2] = o->oPosZ;
            v[3] = radius > height / 2 ? radius : height / 2;
        }
    }
    return n;
}

/* ---- Put down ---- */

#define CREATURE_SUNK 1500.f /* (how far into the ground the hand can be and still mean the ground above it) */

/* The ground it can be put down on at p, its height; 0 if there's none (or, for a boss, only a drop to its death) */
static int unity_creature_ground(struct Object *o, float x, float y, float z, float *height) {
    struct Surface *floor;
    if (fabsf(x) >= LEVEL_BOUNDARY_MAX || fabsf(z) >= LEVEL_BOUNDARY_MAX || fabsf(y) > 30000.f) return 0;
    *height = find_floor(x, y, z, &floor);
    if (!floor) return 0;
    return !unity_creature_is(o, CREATURE_BOSS) || (floor->type != SURFACE_DEATH_PLANE && floor->type != SURFACE_VERTICAL_WIND);
}

/* Held, and to do nothing of its own meanwhile */
static int unity_creature_kept_still(struct Object *o) {
    struct Surface *floor;
    if (o != unity_held_obj || unity_object_in_room(o)) return 0;
    if (unity_creature_is(o, CREATURE_HOME)) return 1;
    find_floor(o->oPosX, o->oPosY, o->oPosZ, &floor);
    return floor == NULL;
}

/* Let go of in the level where it is, having been picked up at `from`: 1 if it stays there, 0 if there's no ground
 * under it there, and it's back at `from` */
static int unity_creature_put_down(struct Object *o, const float from[3]) {
    float ground;
    if (!unity_creature_ground(o, o->oPosX, o->oPosY, o->oPosZ, &ground)) {
        if (!unity_creature_ground(o, o->oPosX, o->oPosY + CREATURE_SUNK, o->oPosZ, &ground)) {
            /* (out of the treasure chest, it has been nowhere in the level: a step in front of Mario) */
            s16 yaw = gMarioState->faceAngle[1];
            float nearMario[3] = { gMarioState->pos[0] + sins(yaw) * 220.f, gMarioState->pos[1] + 60.f,
                                   gMarioState->pos[2] + coss(yaw) * 220.f };
            unity_object_place(o, unity_spawned(o) ? nearMario : from);
            o->oFloor = NULL;
            return 0;
        }
        o->oPosY = ground;
    }
    if (unity_creature_is(o, CREATURE_STAMPS)) o->oAction = 2; /* (falling: grindel_thwomp_act_2) */
    if (unity_creature_is(o, CREATURE_GROUND)) {
        o->oHomeX = o->oPosX; o->oHomeY = ground; o->oHomeZ = o->oPosZ;
    } else if (unity_creature_is(o, CREATURE_HOME)) {
        o->oHomeX += o->oPosX - from[0]; o->oHomeY += o->oPosY - from[1]; o->oHomeZ += o->oPosZ - from[2];
    }
    return 1;
}
