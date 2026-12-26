// cc -O2 -fsanitize=address,undefined test_particles.c -o /tmp/tp -lm && /tmp/tp
#include "particles_core.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
enum { N = 200, FRAMES = 5000 };
typedef struct System {
  char pad[SYSTEM_STATE];
  char *state, *modules;
  struct System *emits[2];
  int id;
} System;
static System *sys[N];
static double got[N], frame_time;
static int calls[N], last_call[N], frame, updated;

static void mark(void *p) {
  System *s = p;
  if (!s->modules[CHILDREN_ON])
    return;
  for (int i = 0; i < 2; i++)
    if (s->emits[i]) {
      s->emits[i]->state[STATE_IS_CHILD] = 1;
      mark(s->emits[i]);
    }
}
static void step(System *p, float scale) {
  assert(last_call[p->id] != frame); // never twice in a frame
  last_call[p->id] = frame;
  got[p->id] += scale * frame_time;
  calls[p->id]++;
  updated++;
  for (int i = 0; i < 2; i++)
    if (p->emits[i])
      step(p->emits[i], scale);
}
// As Unity does it: forget who is emitted, mark again from the list, update the rest.
static void update(float scale, float dt, void **s, size_t n) {
  assert(dt == -1 && n);
  for (size_t i = 0; i < n; i++)
    ((System *)s[i])->state[STATE_IS_CHILD] = 0;
  for (size_t i = 0; i < n; i++)
    mark(s[i]);
  bool wait = true;
  for (size_t i = 0; i < n; i++) {
    assert(wait || !must_wait(s[i])); // colliding ones first
    wait = must_wait(s[i]);
    if (!((System *)s[i])->state[STATE_IS_CHILD])
      step(s[i], scale);
  }
}
static void still(float scale, float dt, void **s, size_t n) {
  assert(scale == 1 && dt == -1 && s == (void **)sys && n == N);
}
// Compare the entire sequence with the former two-pass scheduler. Unity
// must see the same order within each priority group, including emitters.
static void check_order(void **systems, size_t count) {
  void *order[MOST_SYSTEMS];
  for (int half = 0; half < 2; half++) {
    size_t n = particle_order(systems, count, half, order);
    size_t k = 0;
    for (int wait = 1; wait >= 0; wait--)
      for (size_t i = 0; i < count; i++) {
        System *s = systems[i];
        uintptr_t p = (uintptr_t)s;
        int group = s->state[STATE_IS_CHILD] || s->modules[CHILDREN_ON] ? 0 : (p >> 5 ^ p >> 8 ^ p >> 11) & 1;
        if (group == half && must_wait(s) == wait) {
          assert(k < n && order[k] == s);
          k++;
        }
      }
    assert(k == n);
  }
}
int main(void) {
  srand(7);
  for (int i = 0; i < N; i++) {
    sys[i] = calloc(1, sizeof *sys[i] + rand() % 300);
    sys[i]->state = calloc(1, 64);
    sys[i]->modules = calloc(1, 0x1300);
    sys[i]->id = i;
    last_call[i] = -1;
    int type = i % 10 < 3;
    sys[i]->modules[COLLISION_ON] = i % 10 < 4; // 3 of 10 with the world, 1 with planes
    memcpy(sys[i]->modules + COLLISION_TYPE, &type, sizeof type);
    sys[i]->modules[TRIGGER_ON] = i == 77;
  }
  // Colliding systems that emit others, the reverse, and a chain of three.
  for (int i = 0; i + 9 < N; i += 20) {
    sys[i]->emits[0] = sys[i + 5], sys[i]->emits[1] = sys[i + 1];
    sys[i + 7]->emits[0] = sys[i + 2];
    sys[i + 5]->emits[0] = sys[i + 8];
    sys[i]->modules[CHILDREN_ON] = sys[i + 7]->modules[CHILDREN_ON] = sys[i + 5]->modules[CHILDREN_ON] = 1;
  }
  check_order((void **)sys, 0);
  for (int i = 0; i < N; i++)
    mark(sys[i]);
  check_order((void **)sys, N);
  void *full[MOST_SYSTEMS];
  for (size_t i = 0; i < MOST_SYSTEMS; i++)
    full[i] = sys[(i * 13) % N];
  check_order(full, MOST_SYSTEMS);
  for (size_t i = 0; i < MOST_SYSTEMS; i++)
    full[i] = sys[5]; // emitted, no collision, all in the deferred group
  check_order(full, MOST_SYSTEMS);
  for (int i = 0; i < N; i++)
    sys[i]->state[STATE_IS_CHILD] = 0;
  ParticleTurns t = {0};
  double total = 0;
  int per_frame[2] = {0};
  for (frame = 0; frame < FRAMES; frame++) {
    float now = frame % 97 == 5 ? 0 : 0.016f + (rand() % 100) * 1e-4f + (frame % 50 == 7 ? 0.05f : 0);
    bool all = frame % 211 == 9;
    frame_time = now;
    total += now;
    updated = 0;
    if (now == 0) {
      // One call with no time in it, as Unity makes it.
      ParticleTurns before = t;
      update_in_turns(&t, still, mark, 1, -1, 0, all, (void **)sys, N);
      assert(!memcmp(&t, &before, sizeof t));
      continue;
    }
    update_in_turns(&t, update, mark, 1, -1, now, all, (void **)sys, N);
    if (all || 2 * now > LONGEST_STEP)
      assert(updated == N && t.owed[0] == 0 && t.owed[1] == 0);
    else
      per_frame[t.turn] = updated;
  }
  for (int i = 0; i < N; i++)
    assert(calls[i] >= FRAMES / 2 - FRAMES / 90 && fabs(got[i] + t.owed[half_of(sys[i])] - total) < 1e-2);
  assert(per_frame[0] + per_frame[1] == N && per_frame[0] > N / 3 && per_frame[1] > N / 3);
  printf("ok: %d frames, halves %d and %d of %d, %.2f s each\n", FRAMES, per_frame[0], per_frame[1], N, total);
  return 0;
}
