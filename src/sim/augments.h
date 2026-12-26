#pragma once
#include "sim/types.h"
namespace sg {
enum Augment : u8 {
  QUARRY,
  AFTERBURNER,
  EXCAVATOR,
  LIFELINE,
  FALLOUT,
  DEMOLITION,
  SKYHOOK,
  POCKET_SUN,
  VAMPIRE,
  REPRISAL,
  MAGNET,
  FROST,
  QUICKDRAW,
  BLAST_BOOTS,
  MASON,
  EXECUTION,
  SECOND_WIND,
  RAM,
  TOXIN,
  FORTIFY,
  MOMENTUM,
  SALVAGE,
  TEMPEST,
  AEGIS,
  NUM_CARDS
};
inline bool has(const Hero& h, Augment card) {
  for (int n = 0; n < h.augmentCount; n++)
    if (h.augments[n] == card) return true;
  return false;
}
} // namespace sg
