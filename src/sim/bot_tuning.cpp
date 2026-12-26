// Every number worth balancing for the bots. Ability hints start from docs/DESIGN.md; `sg_headless --probe` prints what
// the sim really does (projectile speeds, defined ranges) next to these so they can be corrected.
#include "sim/bot_internal.h"

namespace sg::bot {
//                       react think  cast   gap  err floor settle lead turn accel  disc dodge focus judge strafe uptime
const Skill kSkill[4] = {{.45f, .50f, .40f, 1.2f, 8.5f, .45f, 1.5f, .45f, 4.5f, 30.f, .25f, .12f, .20f, .30f, .35f, .62f},
                         {.31f, .33f, .23f, .65f, 5.0f, .36f, 1.0f, .72f, 7.0f, 55.f, .55f, .38f, .50f, .60f, .65f, .85f},
                         {.20f, .20f, .13f, .30f, 2.8f, .28f, .70f, .90f, 10.f, 90.f, .80f, .65f, .80f, .85f, .85f, .96f},
                         {.12f, .13f, .07f, .12f, 1.5f, .20f, .45f, 1.0f, 14.f, 140.f, 1.f, .88f, 1.f, 1.f, 1.f, 1.f}};

const Rules kRules;

// ideal depth melee pusher squish dive | {range, radius, speed, windup} for B 1 2 3 U
const KitHint kKit[NUM_HERO_KITS] = {
    /* BRAKKA   */ {2.3f, 0, true, true, .15f, .6f, {{3.2f, 1.2f, 0, .12f}, {14, 1.4f, 26, .1f}, {5, 4, 0, .1f}, {12, 1.5f, 20, 0}, {18, 7, 0, .7f}}},
    /* NYX      */ {2.0f, 7, true, false, .75f, 1.f, {{2.9f, 1, 0, .08f}, {9, 1.2f, 32, 0}, {13, .7f, 26, 0}, {0, 0, 0, 0}, {9, 9, 0, 0}}},
    /* CINDER9  */ {6.0f, 1, false, false, .30f, .5f, {{9, 1.5f, 0, 0}, {24, 3, 18, .1f}, {5, 5, 0, .1f}, {10, 2, 0, .6f}, {24, 1.6f, 0, .3f}}},
    /* ODESSA   */ {20.f, 12, false, false, 1.f, 0, {{28, .3f, 0, .08f}, {40, .9f, 0, .15f}, {20, 3, 20, .1f}, {9, 1.8f, 0, 0}, {45, 5, 0, 1.2f}}},
    /* THORNE   */ {13.f, 9, false, false, .60f, 0, {{22, .5f, 20, 0}, {16, 1.2f, 24, .1f}, {16, 5, 0, 0}, {16, 3.5f, 0, 0}, {12, 12, 0, .1f}}},
    /* VOLTA    */ {12.f, 8, false, false, .95f, .2f, {{18, .6f, 0, 0}, {22, 3, 9, 0}, {8, 3, 0, 0}, {18, 0, 0, 0}, {14, 9, 0, .3f}}},
    /* GRIMSHAW */ {2.8f, 1, true, false, .20f, .5f, {{3.6f, 1.5f, 0, .2f}, {18, .8f, 30, .1f}, {22, 1.6f, 26, .1f}, {0, 0, 0, 0}, {40, 4, 18, .3f}}},
    /* KITSURA  */ {2.1f, 3, true, false, .65f, .8f, {{3, 1, 0, .08f}, {7, 1.2f, 28, 0}, {0, 0, 0, 0}, {20, .6f, 14, 0}, {10, 4, 0, .2f}}},
    /* PIP      */ {17.f, 12, false, false, .95f, 0, {{26, 2, 24, 0}, {20, 3, 20, .2f}, {9, 2.2f, 0, 0}, {5, 0, 0, 0}, {28, 9, 26, 2.2f}}},
    /* SERAPH   */ {13.f, 8, false, true, .90f, .1f, {{24, .4f, 22, 0}, {22, 4, 10, 0}, {6, 6, 0, 0}, {18, 4, 0, .3f}, {22, 9, 0, .4f}}}};

// {id, tank, melee, ranged, support}: fill in when the gameplay lane publishes ids.
const AugHint kAug[] = {{"placeholder", 0, 0, 0, 0}};
const int kAugCount = int(sizeof(kAug) / sizeof(kAug[0]));
}  // namespace sg::bot
