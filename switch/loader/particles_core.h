// Which particle systems to update in a frame, and in what order. Engine-independent
// part of particles.c, shared with test_particles.c.
//
// Every system is updated on each second frame with the time of both. One half of
// them goes on even frames and the other on odd ones, so every frame carries the
// same load. Unity then waits for the systems that collide with the world. Those go
// first in the list, so the workers have them done soonest.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Longest time one combined update may cover. Slower frames update everything.
#define LONGEST_STEP 0.070f
enum { MOST_SYSTEMS = 1024 };

// Fields of ParticleSystem (Unity 2023.2.22f1). particles.c checks that the engine's
// code reads them at these offsets.
enum {
  SYSTEM_STATE = 56,
  SYSTEM_MODULES = 64,
  STATE_IS_CHILD = 32, // updated by the system that emits it
  COLLISION_ON = 4040,
  COLLISION_TYPE = 4044, // 1: the world
  TRIGGER_ON = 0x11e0,
  CHILDREN_ON = 0x1228,
};
typedef void (*ParticleUpdate)(float scale, float dt, void **systems, size_t count);
// Sets STATE_IS_CHILD on the systems this one emits, and on theirs.
typedef void (*ParticleMark)(void *system);

static inline const char *part(const void *system, int offset) {
  const char *p;
  memcpy(&p, (const char *)system + offset, sizeof p);
  return p;
}
// A system updates the ones it emits, and Unity recognises those only when both are in
// the same call. So all of them share a half.
static inline int half_of(const void *system) {
  if (part(system, SYSTEM_STATE)[STATE_IS_CHILD] || part(system, SYSTEM_MODULES)[CHILDREN_ON])
    return 0;
  uintptr_t p = (uintptr_t)system;
  return (p >> 5 ^ p >> 8 ^ p >> 11) & 1;
}
static inline bool must_wait(const void *system) {
  const char *m = part(system, SYSTEM_MODULES);
  int type;
  memcpy(&type, m + COLLISION_TYPE, sizeof type);
  return m[TRIGGER_ON] || (m[COLLISION_ON] && type == 1);
}

typedef struct {
  float owed[2]; // time each half has not been updated for
  int turn;
} ParticleTurns;

// Replaces one per-frame update. now is the frame's time, zero while time stands still.
static inline void update_in_turns(ParticleTurns *t, ParticleUpdate update, ParticleMark mark, float scale, float dt,
                                   float now, bool all, void **systems, size_t count) {
  static void *order[MOST_SYSTEMS];
  if (now > 0) {
    t->owed[0] += now;
    t->owed[1] += now;
    t->turn ^= 1;
  }
  if (now <= 0 || count > MOST_SYSTEMS) {
    // Too many to sort: everyone gets the longer time owed. Never seen in play.
    float owed = t->owed[0] > t->owed[1] ? t->owed[0] : t->owed[1];
    update(now > 0 ? scale * owed / now : scale, dt, systems, count);
    if (now > 0)
      t->owed[0] = t->owed[1] = 0;
    return;
  }
  // Systems emitted for the first time are not marked yet.
  for (size_t i = 0; i < count; i++)
    if (part(systems[i], SYSTEM_MODULES)[CHILDREN_ON])
      mark(systems[i]);
  all |= 2 * now > LONGEST_STEP;
  for (int half = 0; half < 2; half++) {
    if (half != t->turn && !all)
      continue;
    size_t n = 0;
    for (int wait = 1; wait >= 0; wait--)
      for (size_t i = 0; i < count; i++)
        if (half_of(systems[i]) == half && must_wait(systems[i]) == wait)
          order[n++] = systems[i];
    if (n)
      update(scale * t->owed[half] / now, dt, order, n);
    t->owed[half] = 0;
  }
}
