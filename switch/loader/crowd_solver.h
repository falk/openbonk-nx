#pragma once
#include <stdint.h>
#include <stdbool.h>

// World-space upright capsule. Half is the length of one straight half,
// excluding the end cap. The engine integrates the returned velocity once.
typedef struct {
  float x, y, z;
} Vec;
typedef struct {
  Vec p, v;
  float radius, half, inv_mass;
} Body;
enum { CROWD_MAX = 700, CONTACT_MAX = 32768 };
typedef struct {
  Vec normal;
  float target, impulse, effective_mass;
  uint16_t a, b;
} Contact;
typedef struct {
  // Pre-solve velocities, to write back only the bodies that changed.
  Vec saved[CROWD_MAX];
  Contact contacts[CONTACT_MAX];
  // Padded so the last SIMD load stays inside the array.
  float x[CROWD_MAX + 4], y[CROWD_MAX + 4], z[CROWD_MAX + 4];
  float reach[CROWD_MAX + 4], half[CROWD_MAX + 4], rad[CROWD_MAX + 4];
  float min_x[CROWD_MAX + 4], max_x[CROWD_MAX + 4];
  uint16_t order[CROWD_MAX + 4];
  // Velocity and inverse mass together: one aligned load per contact side.
  _Alignas(16) float motion[CROWD_MAX][4];
  int pairs, tested, count;
} CrowdScratch;
// Failure leaves body velocities untouched. Caller can use Unity for this tick.
bool crowd_step(CrowdScratch *s, Body *b, int n, float dt);
// NEON sphere-vs-upright-capsule query over the last solved X-sorted bodies.
// Writes original body indices into out_idx[0..max_out-1] and returns match count.
int crowd_sphere_query(const CrowdScratch *s, int n, float cx, float cy, float cz, float radius,
                       int *out_idx, int max_out);
