// Every number worth balancing for the bots. Ability hints start from docs/DESIGN.md; `sg_headless --probe` prints what
// the sim really does (projectile speeds, defined ranges) next to these so they can be corrected.
#include "sim/bot_internal.h"
#include <cstring>

namespace sg::bot {
//                       react think  cast   gap  err floor settle lead turn accel  disc dodge focus judge strafe uptime
Skill kSkill[4] = {{.45f, .50f, .42f, 1.4f, 9.0f, .50f, 1.6f, .40f, 4.5f, 30.f, .20f, .10f, .20f, .30f, .30f, .50f},
                   {.31f, .33f, .25f, .85f, 6.5f, .42f, 1.1f, .60f, 7.0f, 55.f, .50f, .35f, .50f, .60f, .60f, .70f},
                   {.20f, .20f, .14f, .40f, 3.6f, .32f, .75f, .85f, 10.f, 90.f, .78f, .62f, .80f, .85f, .85f, .87f},
                   {.12f, .13f, .07f, .10f, 1.4f, .20f, .45f, 1.0f, 14.f, 140.f, 1.f, .90f, 1.f, 1.f, 1.f, 1.f}};

Rules kRules[4];

float* knob(int difficulty, const char* name) {
  if (difficulty < 0 || difficulty > 3) return nullptr;
  Skill& s = kSkill[difficulty]; Rules& r = kRules[difficulty];
#define KNOB(o, f) if (!std::strcmp(name, #f)) return &o.f;
  KNOB(s, reaction) KNOB(s, thinkEvery) KNOB(s, castEvery) KNOB(s, castGap) KNOB(s, aimErr) KNOB(s, aimFloor) KNOB(s, aimSettle) KNOB(s, lead)
  KNOB(s, turnRate) KNOB(s, turnAccel) KNOB(s, discipline) KNOB(s, dodge) KNOB(s, focus) KNOB(s, judgement) KNOB(s, strafe) KNOB(s, uptime)
  KNOB(r, towerRange) KNOB(r, towerStrength) KNOB(r, dashDist) KNOB(r, hopMax) KNOB(r, jumpUp) KNOB(r, pitY) KNOB(r, contactRange) KNOB(r, engageAt)
  KNOB(r, engageDrop) KNOB(r, retreatAt) KNOB(r, retreatDrop) KNOB(r, boldPerSec) KNOB(r, retreatHp) KNOB(r, reliefHp) KNOB(r, homeHp) KNOB(r, castThreshold) KNOB(r, spacing) KNOB(r, experiment)
#undef KNOB
  return nullptr;
}

// ideal depth melee pusher squish dive | {range, radius, speed, windup} for B 1 2 3 U
const KitHint kKit[NUM_HERO_KITS] = {
    /* BRAKKA   */ {2.3f, 0, true, true, .15f, .6f, {{3, 1.2f, 0, .05f}, {14, 1.4f, 0, .1f}, {8, 4, 0, .1f}, {12, 1.3f, 22, 0}, {18, 7, 0, .9f}}},
    /* NYX      */ {2.0f, 7, true, false, .75f, 1.f, {{3, 1, 0, .05f}, {9, 1.2f, 33, 0}, {13, .6f, 25, 0}, {0, 0, 0, 0}, {9, 9, 0, 0}}},
    /* CINDER9  */ {6.0f, 1, false, false, .30f, .5f, {{9, 2, 0, 0}, {24, 3, 19, .1f}, {5, 5, 0, .05f}, {10, 4, 0, .8f}, {24, 1.6f, 0, .2f}}},
    /* ODESSA   */ {20.f, 12, false, false, 1.f, 0, {{28, .15f, 0, .03f}, {39, .7f, 0, .05f}, {20, 3, 24, .1f}, {9, 1.8f, 0, 0}, {45, 5, 0, 1.2f}}},
    /* THORNE   */ {13.f, 9, false, false, .60f, 0, {{22, .6f, 28, 0}, {15, 1.2f, 0, .05f}, {18, 5, 0, 0}, {16, 3.5f, 0, 0}, {12, 12, 0, .1f}}},
    /* VOLTA    */ {12.f, 8, false, false, .95f, .2f, {{18.5f, .3f, 0, 0}, {22, 3, 9, 0}, {8, 3.2f, 0, 0}, {18, .8f, 0, 0}, {20, 9, 0, .5f}}},
    /* GRIMSHAW */ {2.8f, 1, true, false, .20f, .5f, {{3.5f, 1.5f, 0, .05f}, {17, .5f, 30, .05f}, {22, 1.6f, 27, .05f}, {0, 0, 0, 0}, {38, 3, 20, .1f}}},
    /* KITSURA  */ {2.1f, 3, true, false, .65f, .8f, {{3, 1, 0, .05f}, {7, 1.2f, 30, 0}, {0, 0, 0, 0}, {21, .7f, 24, 0}, {9.5f, 3, 0, .3f}}},
    /* PIP      */ {17.f, 12, false, false, .95f, 0, {{23, 1.9f, 24, 0}, {22, 2.5f, 19, .5f}, {9, 2.2f, 0, 0}, {5, 0, 0, 0}, {31, 9, 0, 2.2f}}},
    /* SERAPH   */ {13.f, 8, false, true, .90f, .1f, {{23, .35f, 23, 0}, {22, 4, 10, 0}, {6, 6, 0, 0}, {18, 4, 0, .1f}, {22, 9, 0, .4f}}}};

// {id, tank, melee, ranged, support}. Cards the keyword scoring in pickAugment() would misjudge.
const AugHint kAug[] = {
    {"lifeline", .6f, .6f, .6f, .6f},    {"fallout", .3f, .7f, .8f, .1f},   {"tempest", .3f, 1.f, 1.f, .4f},     {"aegis", .9f, .4f, .4f, 1.4f},
    {"vampire", .5f, 1.2f, .9f, .2f},    {"execution", .3f, .9f, 1.f, .3f}, {"toxin", .5f, .5f, .9f, .4f},       {"momentum", .3f, 1.2f, .5f, .2f},
    {"quarry", 1.f, .1f, .6f, 0.f},      {"reprisal", .9f, .5f, 0.f, .2f},  {"fortify", 1.f, .7f, .5f, .6f},     {"wind", .7f, .5f, .5f, .7f},
    {"frost", .4f, .7f, .7f, .7f},       {"excavator", .3f, .2f, .5f, .1f}, {"demolition", .8f, .1f, .1f, .6f},  {"ram", .3f, .2f, .5f, .1f},
    {"quickdraw", .2f, .5f, .7f, .1f},   {"boots", .2f, .4f, .3f, .1f},     {"skyhook", .3f, .4f, .4f, .3f},     {"afterburner", .5f, .6f, .1f, .1f},
    {"magnet", .2f, .2f, .2f, .3f},      {"sun", .2f, .1f, .1f, .8f},       {"mason", .1f, .1f, .1f, .5f},       {"salvage", .5f, .3f, .6f, .2f}};
const int kAugCount = int(sizeof(kAug) / sizeof(kAug[0]));
}  // namespace sg::bot
