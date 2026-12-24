// Fixed-capacity XP billboard stream for the stock APK profile experiment.
#pragma once
#include "crowd_solver.h"
#include <math.h>
#include <stdint.h>
enum { ORB_LIMIT = 256 };
typedef struct {
  float u, v;
} OrbUV;
typedef struct {
  Vec p;
  float half, depth, age;
  uint32_t color;
} Orb;
typedef struct {
  Vec *positions, *normals;
  OrbUV *uv;
  uint32_t *colors;
} OrbStream;
static void orb_indices(int *out) {
  for (int q = 0; q < ORB_LIMIT; q++) {
    int i = q * 4;
    *out++ = i;
    *out++ = i + 1;
    *out++ = i + 2;
    *out++ = i;
    *out++ = i + 2;
    *out++ = i + 3;
  }
}
static void orb_write(OrbStream out, const Orb *orbs, int count, Vec right, Vec up, Vec forward) {
  // 0.1.45 XP atlas. Row 12, 7 frames per half second.
  if (count < 1 || count > ORB_LIMIT)
    return;
  int order[ORB_LIMIT];
  for (int i = 0; i < count; i++) {
    int at = i;
    while (at && orbs[order[at - 1]].depth < orbs[i].depth) {
      order[at] = order[at - 1];
      at--;
    }
    order[at] = i;
  }
  for (int i = 0; i < count; i++) {
    const Orb *a = orbs + order[i];
    float cycles = a->age * 2;
    int frame = (int)((cycles - floorf(cycles)) * 7);
    for (int k = 0; k < 4; k++) {
      int j = i * 4 + k;
      float dx = (k >= 2 ? 1 : -1) * a->half, dy = (k == 1 || k == 2 ? 1 : -1) * a->half;
      out.positions[j] = (Vec){a->p.x + dx * right.x + dy * up.x, a->p.y + dx * right.y + dy * up.y,
                               a->p.z + dx * right.z + dy * up.z};
      out.normals[j] = (Vec){-forward.x, -forward.y, -forward.z};
      out.colors[j] = a->color;
      out.uv[j] = (OrbUV){(frame + (k >= 2)) / 32.f, (dy > 0 ? 4 : 3) / 16.f};
    }
  }
  // Trailing triangles have zero area. Keep the index buffer immutable.
  for (int i = count * 4; i < ORB_LIMIT * 4; i++)
    out.positions[i] = orbs[0].p;
}
