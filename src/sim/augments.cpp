#include "sim/sim.h"
#include "sim/augments.h"
namespace sg {
static constexpr AugmentDef cards[] = {
    {"quarry", "Bloodstone", "Carving a crater restores 4% health, once per second.", 1},
    {"afterburner", "Afterburner", "Dashing leaves an explosion behind.", 1},
    {"excavator", "Excavator", "Basic attacks punch small craters into the ground.", 0},
    {"lifeline", "Rift Rebound", "Once per match, bounce out of the rift with a shockwave.", 2},
    {"fallout", "Fallout", "Hero kills detonate a miniature nuke.", 2},
    {"demolition", "Fault Line", "Walls you raise explode on expiry. Dashes raise a temporary pillar.", 1},
    {"skyhook", "Air Steps", "Jump a second time in the air.", 1},
    {"sun", "Pocket Sun", "Health relics also heal nearby allies.", 0},
    {"vampire", "Red Harvest", "Basic attacks against heroes restore 18% of damage dealt.", 1},
    {"reprisal", "Reprisal", "Return a quarter of melee damage to the attacker.", 1},
    {"magnet", "Lodestone", "Collect relics from 6 m away.", 0},
    {"frost", "Frostbite", "Basic hits slow enemies for 0.8 s.", 0},
    {"quickdraw", "Quickdraw", "Dashing resets your basic attack and grants attack speed for 2 s.", 0},
    {"boots", "Blast Boots", "Taking off with a jump blasts nearby enemies away.", 0},
    {"mason", "Keystone", "Dashing repairs the ground beneath your destination.", 0},
    {"execution", "Last Word", "Basic hits critically strike heroes under 30% health.", 1},
    {"wind", "Second Wind", "Recover health after 5 s without taking damage.", 0},
    {"ram", "Battering Ram", "Basic attacks against structures deal double damage.", 1},
    {"toxin", "Wildfire", "Ability hits set heroes on fire for 2 s.", 1},
    {"fortify", "Ironheart", "Start each life with a shield for 20% of maximum health.", 1},
    {"momentum", "Momentum", "Takedowns refresh dash and grant a burst of speed.", 1},
    {"salvage", "Scrap Armour", "Minion kills grant stacking shields up to 25% health.", 0},
    {"tempest", "Stormcall", "Every fourth basic hit releases a lightning blast.", 2},
    {"aegis", "Aegis", "Casting your ultimate shields nearby allies for 6 s.", 2}};
static_assert(sizeof(cards) / sizeof(cards[0]) == NUM_CARDS);
int augmentCount() { return NUM_CARDS; }
const AugmentDef& augmentDef(int i) { return cards[clamp(i, 0, int(NUM_CARDS) - 1)]; }
} // namespace sg
