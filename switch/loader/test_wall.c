// Exercise the real wall hook against synthetic IL2CPP fields and a live clock.
#include "pursuit.h"
#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

typedef struct {
  void *header[2];
  Vec *native;
} BodyRef;
typedef struct {
  void *header[2];
  bool flying, retreat;
  float range;
} Data;
typedef struct {
  void *header[2];
  uint32_t id;
  int flags, state;
  Data *data;
  BodyRef *target;
} Enemy;
typedef struct {
  void *header[2];
  Enemy *owner;
  BodyRef *body;
  int state;
  bool climbing;
  float next;
} Movement;
static Data data = {.flying = true};
static BodyRef body = {.native = &(Vec){0}}, target = {.native = &(Vec){1, 0, 0}};
static Enemy enemy = {.id = 7, .data = &data, .target = &target};
static Movement movement = {.owner = &enemy, .body = &body};
static struct ClockData {
  int paused;
  float time;
} clock_data;
static bool running = true, owned = true;
static struct {
  int owner, body, state, estate, data, target, flying, retreat, range;
  void *time;
  unsigned failed;
} ai = {offsetof(Movement, owner), offsetof(Movement, body), offsetof(Movement, state),
        offsetof(Enemy, state), offsetof(Enemy, data), offsetof(Enemy, target),
        offsetof(Data, flying), offsetof(Data, retreat), offsetof(Data, range), &clock_data.time, 0};
static void *ref(void *obj, int off) {
  void *value = NULL;
  if (obj && off)
    memcpy(&value, (char *)obj + off, sizeof value);
  return value;
}

enum Fault { OK, NO_SYMBOL, NO_BASE, BAD_TIME, NEGATIVE_TIME, LARGE_TIME, NO_NEXT, BAD_NEXT,
             WRONG_RESULT, CHANGED_STATE, CHANGED_DEADLINE };
static enum Fault fault;
static int calls, positions;
static uintptr_t method = 0x1000;
static struct {
  uintptr_t base, text_size;
} module = {0x1000, 0x100}, *g_il2cpp = &module;
static int member(void *type, const char *name) {
  if (type == &enemy && !strcmp(name, "<id>k__BackingField"))
    return offsetof(Enemy, id);
  if (type == &enemy && !strcmp(name, "enemyFlag"))
    return offsetof(Enemy, flags);
  if (type == &movement && !strcmp(name, "isClimbing"))
    return offsetof(Movement, climbing);
  if (type == &movement && !strcmp(name, "nextClimbCheckTime") && fault != NO_NEXT)
    return offsetof(Movement, next) + (fault == BAD_NEXT);
  return 0;
}
static void *statics(void *type) {
  assert(type == &clock_data);
  return fault == NO_BASE ? NULL : &clock_data;
}
static uintptr_t so_sym(void *mod, const char *name) {
  assert(mod == &module && !strcmp(name, "il2cpp_class_get_static_field_data"));
  return fault == NO_SYMBOL ? 0 : (uintptr_t)statics;
}
static int offset(void *field) {
  assert(field == &clock_data.time);
  if (fault == NEGATIVE_TIME)
    return -4;
  if (fault == LARGE_TIME)
    return 8192;
  return offsetof(struct ClockData, time) + (fault == BAD_TIME);
}
static void position(void *handle, Vec *out) {
  positions++;
  *out = *(Vec *)handle;
}
static struct {
  int native;
  int (*offset)(void *);
  void (*position)(void *, Vec *);
} api = {offsetof(BodyRef, native), offset, position};
static float original(void *self, const void *info) {
  assert(self == &movement && info == &method);
  calls++;
  // Stock checks the wall on every active climb, even before the deadline.
  if (movement.climbing || !(movement.next > clock_data.time)) {
    movement.climbing = true;
    return 8;
  }
  if (fault == CHANGED_STATE)
    movement.climbing = true;
  if (fault == CHANGED_DEADLINE)
    movement.next += 1;
  return fault == WRONG_RESULT ? 3 : 0;
}
static uintptr_t hook_arm64_replace(uintptr_t pc, uintptr_t replacement) {
  assert(pc == method && replacement);
  return (uintptr_t)original;
}
#ifdef SD_LOG
typedef uint64_t u64;
static u64 armGetSystemTick(void) {
  static u64 tick;
  return ++tick;
}
#endif
#ifdef WALL_COMPARE
static bool use_original;
#endif
#include "wall_bridge.h"

static void install(enum Fault problem) {
  memset(&wall, 0, sizeof wall);
  fault = problem;
  calls = positions = 0;
  movement.climbing = false;
  movement.next = 2;
  clock_data.time = 1;
  assert(setup_wall(&movement, &enemy, &clock_data, &method));
}
static float check(void) { return climb(&movement, &method); }

int main(void) {
  install(OK);
  assert(wall.time == &clock_data.time);
  for (int i = 0; i < 256; i++)
    assert(check() == 0 && calls == i + 1);
  assert(wall.verified == 256 && check() == 0 && calls == 256 && !positions);
#ifdef SD_LOG
  assert(wall.cooldowns == 1 && wall.elapsed == 257);
#endif
  // Changing the frame clock without advancing the physics tick must be visible.
  clock_data.time = movement.next;
  assert(check() == 8 && movement.climbing && calls == 257);
  movement.climbing = false;
  clock_data.time++;
  assert(check() == 8 && movement.climbing && calls == 258);
  movement.climbing = false;
  movement.next = NAN;
  assert(check() == 8 && calls == 259);

  // Keep the original method outside gameplay, after a failed pursuit
  // check, or when the owner is absent, even with a future deadline.
  install(OK);
  wall.verified = 256;
  running = false;
  assert(check() == 0 && calls == 1);
  running = true;
  ai.failed = 1;
  assert(check() == 0 && calls == 2);
  ai.failed = 0;
  movement.owner = NULL;
  assert(check() == 0 && calls == 3);
  movement.owner = &enemy;
  assert(check() == 0 && calls == 3);

  install(OK);
  wall.verified = 256;
  movement.climbing = true;
  assert(check() == 8 && calls == 1 && positions == 2);
  wall.tick++;
  assert(check() == 8 && calls == 1); // existing continuation reuse
  // A non-climber hashing to the same slot must still invalidate the old probe.
  movement.climbing = false;
  enemy.id += 1024;
  assert(check() == 0 && calls == 2);
  enemy.id -= 1024;
  movement.climbing = true;
  wall.tick++;
  assert(check() == 8 && calls == 3);
  movement.climbing = false;
  assert(check() == 0 && calls == 4); // same ID also needs invalidation
  assert(check() == 0 && calls == 4);
  movement.climbing = true;
  wall.tick++;
  assert(check() == 8 && calls == 5);
#ifdef WALL_COMPARE
  use_original = true;
  wall.tick++;
  assert(check() == 8 && calls == 6 && wall.checks == 1 && !wall.misses);
  use_original = false;
#endif

  for (enum Fault f = NO_SYMBOL; f <= BAD_NEXT; f++) {
    install(f);
    wall.verified = 256;
    assert(!wall.time && check() == 0 && calls == 1);
  }
  for (enum Fault f = WRONG_RESULT; f <= CHANGED_DEADLINE; f++) {
    install(f);
    assert(check() == (f == WRONG_RESULT ? 3 : 0));
    assert(!wall.time && !wall.verified && calls == 1);
    assert(movement.climbing == (f == CHANGED_STATE));
    assert(movement.next == (f == CHANGED_DEADLINE ? 3 : 2));
    fault = OK;
    movement.climbing = false;
    assert(check() == 0 && calls == 2);
  }
  return 0;
}
