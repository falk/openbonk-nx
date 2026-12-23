#pragma once
#include "crowd_solver.h"

typedef struct {
  Vec position, target, bias, flight_offset;
  float time, overtime, speed, scale, freeze_scale;
  bool flying, stunned, frozen;
} PursuitInput;

typedef struct {
  Vec base, velocity, facing;
  float distance, next, ground, turn;
  bool can_rotate;
} Pursuit;

static inline float distance3(Vec d) { return __builtin_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z); }

// Same thresholds and arithmetic ordering as EnemyMovementRb.FindNextPosition.
// No reciprocal approximation near the heading or range cutoffs.
static inline Pursuit pursue(PursuitInput in) {
  Vec p = in.position, t = in.target;
  float d = distance3((Vec){t.x - p.x, t.y - p.y, t.z - p.z});
  float interval = d < 20 ? 0 : d < 40 ? .2f : d < 80 ? .5f : d < 150 ? 1 : d < 300 ? 3 : 5;
  float bias = d < 20 ? 0 : d * .4f;
  if (bias > 50)
    bias = 50;
  t.x += in.bias.x * bias;
  t.y += in.bias.y * bias;
  t.z += in.bias.z * bias;
  if (in.flying) {
    t.x += in.flight_offset.x;
    t.y += in.flight_offset.y;
    t.z += in.flight_offset.z;
  }
  Vec direction = {t.x - p.x, in.flying ? t.y + 1 - p.y : 0, t.z - p.z};
  Vec facing = {direction.x, 0, direction.z};
  float length = distance3(direction);
  Vec v = {0};
  if (length > 1e-5f) {
    v = (Vec){direction.x / length * in.speed, direction.y / length * in.speed,
              direction.z / length * in.speed};
  }
  if (in.stunned)
    v = (Vec){0, 0, 0};
  else if (in.frozen)
    v = (Vec){v.x * in.freeze_scale, v.y * in.freeze_scale, v.z * in.freeze_scale};
  return (Pursuit){.distance = d,
                   .base = v,
                   .velocity = {v.x * in.scale, v.y * in.scale, v.z * in.scale},
                   .facing = facing,
                   .turn = 10 * in.scale,
                   .next = in.overtime > 60 ? in.time : in.time + interval,
                   .ground = d < 20    ? .5f
                             : d < 40  ? .8f
                             : d < 80  ? 1.5f
                             : d < 150 ? 2.5f
                             : d < 300 ? 4
                                       : in.time + 5,
                   .can_rotate = !in.stunned};
}
