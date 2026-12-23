#pragma once
#include "crowd_solver.h"

// Only a confirmed climb is reusable. Entries contain no managed references.
typedef struct {
  Vec position, heading;
  uint32_t id, tick;
  float velocity;
} WallProbe;

static inline bool reuse_probe(const WallProbe *probe, uint32_t id, uint32_t tick, Vec position,
                               Vec heading) {
  uint32_t age = tick - probe->tick;
  if (probe->id != id || !age || age > 2 || !(probe->velocity > 0))
    return false;
  float dx = position.x - probe->position.x;
  float dy = position.y - probe->position.y;
  float dz = position.z - probe->position.z;
  return dx * dx + dy * dy + dz * dz < .35f * .35f &&
         heading.x * probe->heading.x + heading.z * probe->heading.z > .98f;
}
