#include "crowd_solver.h"
#include "pursuit.h"
#include "wall_cache.h"
static CrowdScratch scratch, reference;
static Body bodies[CROWD_MAX], copy[CROWD_MAX];
bool scalar_step(CrowdScratch *, Body *, int, float);
#define CHECK(x)                                                                                             \
  do {                                                                                                       \
    if (!(x))                                                                                                \
      return __LINE__;                                                                                       \
  } while (0)
static Body body(float x, float y, float vx) { return (Body){{x, y, 0}, {vx, 0, 0}, 0.5f, 1, 1}; }
static int tests(void) {
  Vec start = {0}, ahead = {1, 0, 0};
  WallProbe wall = {start, ahead, 42, 100, 8};
  CHECK(reuse_probe(&wall, 42, 101, start, ahead));
  CHECK(reuse_probe(&wall, 42, 102, (Vec){0, .32f, 0}, ahead));
  CHECK(!reuse_probe(&wall, 42, 103, start, ahead));
  CHECK(!reuse_probe(&wall, 1066, 101, start, ahead));
  CHECK(!reuse_probe(&wall, 42, 101, (Vec){.3f, .2f, 0}, ahead));
  CHECK(!reuse_probe(&wall, 42, 101, start, (Vec){0, 0, 1}));
  wall.velocity = 0;
  CHECK(!reuse_probe(&wall, 42, 101, start, ahead));
  PursuitInput in = {.target = {3, 4, 0}, .time = 8, .speed = 6, .scale = .5f};
  Pursuit p = pursue(in);
  CHECK(p.distance == 5 && p.base.x == 6 && p.velocity.x == 3 && !p.velocity.y && p.turn == 5 && p.can_rotate);
  in.frozen = true;
  in.freeze_scale = .3f;
  p = pursue(in);
  CHECK(p.base.x > 1.7999f && p.base.x < 1.8001f && p.velocity.x > .8999f && p.velocity.x < .9001f && p.can_rotate);
  in.stunned = true;
  p = pursue(in);
  CHECK(!p.base.x && !p.base.y && !p.base.z && !p.velocity.x && !p.can_rotate);
  in.stunned = in.frozen = false;
  in.target = (Vec){0};
  p = pursue(in);
  CHECK(!p.velocity.x && !p.velocity.y && !p.velocity.z);
  in.flying = true;
  in.target = (Vec){3, 3, 0};
  p = pursue(in);
  CHECK(p.velocity.x > 1.7999f && p.velocity.x < 1.8001f && p.velocity.y > 2.3999f && p.velocity.y < 2.4001f);
  in.target = (Vec){20, 0, 0};
  in.bias = (Vec){0, 0, 1};
  p = pursue(in);
  CHECK(p.ground == .8f && p.next == 8.2f && p.facing.z == 8);
  in.overtime = 61;
  in.target.x = 300;
  p = pursue(in);
  CHECK(p.ground == 13 && p.next == 8 && p.facing.z == 50);
  Body b[2] = {body(0, 0, 5), body(1.1f, 0, -5)};
  CHECK(crowd_step(&scratch, b, 2, .02f));
  CHECK(scratch.pairs == 1 && b[0].v.x > 2.49f && b[0].v.x < 2.51f);
  CHECK(b[0].v.x == -b[1].v.x);
  b[0] = body(0, 0, -4);
  b[1] = body(1, 0, 3);
  CHECK(crowd_step(&scratch, b, 2, .02f) && b[0].v.x == -4 && b[1].v.x == 3);
  b[0] = body(0, 0, 0);
  b[1] = body(0, 3.2f, 0);
  CHECK(crowd_step(&scratch, b, 2, .02f) && !scratch.pairs);
  b[1].p.y = 2.8f;
  b[1].inv_mass = 0;
  CHECK(crowd_step(&scratch, b, 2, .02f) && b[0].v.y < 0 && b[1].v.y == 0);
  b[1] = body(0, 0, 0);
  b[0] = b[1];
  b[0].inv_mass = .5f;
  CHECK(crowd_step(&scratch, b, 2, .02f) && b[0].v.x < 0 && b[0].v.x * 2 == -b[1].v.x);
  CHECK(!crowd_step(&scratch, b, 2, 0));
  CHECK(!crowd_step(&scratch, b, CROWD_MAX + 1, .02f));
  for (int i = 0; i < 300; i++)
    bodies[i] = body(0, 0, 1);
  CHECK(!crowd_step(&scratch, bodies, 300, .02f));
  for (int i = 0; i < 300; i++)
    CHECK(bodies[i].v.x == 1 && !bodies[i].v.y && !bodies[i].v.z);
  // The wall stops the first body before it can hit the one behind it.
  bodies[0] = body(0, 0, 100);
  bodies[1] = body(1, 0, 0);
  bodies[1].inv_mass = 0;
  bodies[2] = body(2.5f, 0, 0);
  CHECK(crowd_step(&scratch, bodies, 3, .02f));
  CHECK(scratch.pairs == 1 && bodies[0].v.x == 0 && bodies[2].v.x == 0);
  // Two opposing streams of pursuers at constant desired speed should not
  // tunnel through one another or change their total horizontal momentum.
  for (int i = 0; i < 36; ++i) {
    bodies[i] = body(i % 2 ? 10 : -10, 0, 0);
    bodies[i].p.z = (i / 2) * 2;
  }
  for (int tick = 0; tick < 180; ++tick) {
    for (int i = 0; i < 36; ++i)
      bodies[i].v.x = i % 2 ? -15 : 15;
    CHECK(crowd_step(&scratch, bodies, 36, .02f));
    for (int i = 0; i < 36; ++i)
      bodies[i].p.x += bodies[i].v.x * .02f;
    for (int i = 0; i < 36; i += 2) {
      CHECK(bodies[i].v.x == -bodies[i + 1].v.x);
      CHECK(bodies[i + 1].p.x - bodies[i].p.x > .999f);
    }
  }
  // Equal sweep bounds keep their original index order, even when a
  // new body moves past one or more full blocks of eight indices.
  for (int n = 7; n <= 33; n++) {
    for (int i = 0; i < n; i++)
      bodies[i] = copy[i] = body((float)((n - i) / 3), 0, 0);
    CHECK(crowd_step(&scratch, bodies, n, .02f));
    CHECK(scalar_step(&reference, copy, n, .02f));
    for (int i = 0; i < n; i++) {
      CHECK(scratch.order[i] == reference.order[i]);
      if (i && scratch.min_x[i] == scratch.min_x[i - 1])
        CHECK(scratch.order[i - 1] < scratch.order[i]);
    }
  }
  for (int n = 0; n <= CROWD_MAX; n += n < 30 ? 1 : 10) {
    for (int i = 0; i < n; i++) {
      Body a = body((i * 41 % 47) * .44f, (i * 7 % 11) * .4f, (i % 17) - 8);
      a.p.z = (i * 17 % 53) * .39f;
      a.v.z = i % 9;
      a.radius = .2f + (i % 6) * .1f;
      bodies[i] = copy[i] = a;
    }
    CHECK(crowd_step(&scratch, bodies, n, .02f));
    CHECK(scalar_step(&reference, copy, n, .02f));
    CHECK(scratch.pairs == reference.pairs && scratch.tested == reference.tested);
    for (int i = 0; i < n; i++) {
      CHECK(scratch.order[i] == reference.order[i]);
      CHECK(bodies[i].v.x == copy[i].v.x && bodies[i].v.y == copy[i].v.y && bodies[i].v.z == copy[i].v.z);
    }
    if (n >= 10) {
      int got[CROWD_MAX];
      int q = crowd_sphere_query(&scratch, n, 5.0f, 1.0f, 3.0f, 4.0f, got, CROWD_MAX);
      // Targeting consumes the actual indices, not just the hit count.
      bool found[CROWD_MAX];
      for (int i = 0; i < n; ++i)
        found[i] = false;
      for (int i = 0; i < q; ++i) {
        CHECK(got[i] >= 0 && got[i] < n && !found[got[i]]);
        found[got[i]] = true;
      }
      int expect = 0;
      for (int i = 0; i < n; i++) {
        float dx = bodies[i].p.x - 5.0f, dz = bodies[i].p.z - 3.0f;
        float dy = bodies[i].p.y - 1.0f;
        if (dy < 0) dy = -dy;
        dy = dy > bodies[i].half ? dy - bodies[i].half : 0;
        float r = bodies[i].radius + 4.0f;
        CHECK(found[i] == (dx * dx + dy * dy + dz * dz <= r * r));
        if (found[i])
          expect++;
      }
      CHECK(q == expect);
      int limited[3] = {-1, -1, -1};
      int used = crowd_sphere_query(&scratch, n, 5, 1, 3, 4, limited, 2);
      CHECK(used == (q < 2 ? q : 2) && limited[2] == -1);
      for (int i = 0; i < used; i++)
        CHECK(limited[i] == got[i]);
    }
  }
  return 0;
}
#ifdef FREESTANDING_TEST
void _start(void) {
  register long code __asm__("x0") = tests();
  register long exit_syscall __asm__("x8") = 93;
  __asm__ volatile("svc 0" ::"r"(code), "r"(exit_syscall) : "memory");
  __builtin_unreachable();
}
#else
int main(void) { return tests(); }
#endif
