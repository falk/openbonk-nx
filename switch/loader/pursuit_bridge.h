// Included by crowd.c after resolving the IL2CPP metadata helpers.
#include "pursuit.h"
typedef struct {
  float x, y, z, w;
} Rotation;
static struct {
  int owner, body, state, bias, flight, refresh, speed, dist, next, ground, turn, base, velocity, rotation,
      rotate;
  int target, data, estate, debuffs, flying, retreat, range, used, entries;
  void *time, *scale, *overtime, *ice_slow;
  void (*look)(const Vec *, const Vec *, Rotation *);
  void (*original)(void *, const void *);
  unsigned checked, checked_debuffs, hits, skipped, failed;
} ai;
#define READ(type, obj, field) (*(type *)((char *)(obj) + ai.field))
static bool close_vec(Vec x, Vec y) {
  return fabsf(x.x - y.x) < .001f && fabsf(x.y - y.y) < .001f && fabsf(x.z - y.z) < .001f;
}
// EnemyMovementRb looks up only Freeze and Stun. Charm changes the target. All
// other status effects leave steering alone. _count includes removed entries,
// which keep their key: IL2CPP's dictionary marks those with hash code -1.
static bool affects_movement(void *debuffs, int slots, bool *stunned, bool *frozen) {
  enum {
    Poison = 1,
    Freeze = 2,
    Burn = 4,
    Stun = 8,
    Echo = 16,
    Bloodmark = 64,
    Handled = Poison | Freeze | Burn | Stun | Echo | Bloodmark
  };
  void *entries = ref(debuffs, ai.entries);
  uint64_t capacity = 0;
  if (!entries || slots < 0)
    return true;
  memcpy(&capacity, (char *)entries + 24, sizeof capacity);
  if ((uint64_t)slots > capacity)
    return true;
  for (int i = 0; i < slots; i++) {
    struct {
      int hash, next, key;
    } e; // followed by the 8-byte value: 24 bytes each
    memcpy(&e, (char *)entries + 32 + 24 * i, sizeof e);
    if (e.hash == -1)
      continue;
    if (e.hash != e.key || (e.key & ~Handled) || !e.key)
      return true;
    if (e.key == Stun)
      *stunned = true;
    else if (e.key == Freeze)
      *frozen = true;
  }
  return false;
}
static void steer(void *self, const void *info) {
#ifdef CROWD_COMPARE
  if (use_original) {
    ai.original(self, info);
    return;
  }
#endif
  if (!running || ai.failed || READ(int, self, state) != 0)
    goto fallback;
  void *enemy = ref(self, ai.owner);
  if (!enemy || READ(int, enemy, estate) != 0)
    goto fallback;
  void *data = ref(enemy, ai.data), *debuffs = ref(enemy, ai.debuffs);
  if (!data || !debuffs || READ(bool, data, retreat) || READ(float, data, range) > 0)
    goto fallback;
  if (!ai.used)
    ai.used = member(api.klass(debuffs), "_count");
  if (!ai.entries)
    ai.entries = member(api.klass(debuffs), "_entries");
  if (!ai.used || !ai.entries)
    goto fallback;
  int slots = READ(int, debuffs, used);
  bool stunned = false, frozen = false;
  if (slots && affects_movement(debuffs, slots, &stunned, &frozen))
    goto fallback;
  if (frozen && !ai.ice_slow)
    goto fallback;
  // Check enemies with status effects against the game separately.
  unsigned *checks = slots ? &ai.checked_debuffs : &ai.checked;
  PursuitInput in = {.stunned = stunned, .frozen = frozen};
  if (frozen)
    api.sget(ai.ice_slow, &in.freeze_scale);
  api.sget(ai.time, &in.time);
  // Speed refreshes and all status effects still go through the game's rules.
  if (in.time >= READ(float, self, refresh))
    goto fallback;
  void *body = ref(ref(self, ai.body), api.native), *target = ref(ref(enemy, ai.target), api.native);
  if (!body || !target)
    goto fallback;
  api.sget(ai.scale, &in.scale);
  api.sget(ai.overtime, &in.overtime);
  api.position(body, &in.position);
  api.position(target, &in.target);
  in.flying = READ(bool, data, flying);
  in.bias = READ(Vec, self, bias);
  in.flight_offset = READ(Vec, self, flight);
  in.speed = READ(float, self, speed);
  Pursuit out = pursue(in);
  Rotation q = {0, 0, 0, 1};
  if (out.facing.x * out.facing.x + out.facing.z * out.facing.z >= 1e-10f)
    ai.look(&out.facing, &(Vec){0, 1, 0}, &q);
  if (*checks < 512) {
    ai.original(self, info);
    Rotation r = READ(Rotation, self, rotation);
    float similarity = fabsf(r.x * q.x + r.y * q.y + r.z * q.z + r.w * q.w);
    if (!close_vec(READ(Vec, self, velocity), out.velocity) || !close_vec(READ(Vec, self, base), out.base) ||
        fabsf(READ(float, self, dist) - out.distance) > .001f || READ(float, self, next) != out.next ||
        READ(float, self, ground) != out.ground || READ(float, self, turn) != out.turn ||
        READ(bool, self, rotate) != out.can_rotate || !(similarity > .99999f)) {
      ai.failed++;
      REPORT("[pursuit] mismatch sample=%u d=%.5f/%.5f rot=%.6f speed=%.3f\n", ai.checked,
             READ(float, self, dist), out.distance, similarity, in.speed);
    } else
      ++*checks;
    return;
  }
  READ(float, self, dist) = out.distance;
  READ(float, self, next) = out.next;
  READ(float, self, ground) = out.ground;
  READ(float, self, turn) = out.turn;
  READ(Vec, self, base) = out.base;
  READ(Vec, self, velocity) = out.velocity;
  READ(Rotation, self, rotation) = q;
  READ(bool, self, rotate) = out.can_rotate;
#ifdef SD_LOG
  ai.hits++;
#endif
  return;
fallback:
#ifdef SD_LOG
  ai.skipped++;
#endif
  ai.original(self, info);
}
#undef READ
static bool setup_ai(void *movement, void *enemy, void *data, void *time, void *ice, void *mi, void *look) {
  if (!movement || !data || !mi || !look)
    return false;
  ai.look = look;
  ai.ice_slow = ice ? api.field(ice, "slowMultiplier") : NULL;
#define OFFSET(id, type, name)                                                                               \
  if (!(ai.id = member(type, name))) {                                                                       \
    REPORT("[pursuit] missing " name "\n");                                                                  \
    return false;                                                                                            \
  }
  OFFSET(owner, movement, "enemy");
  OFFSET(body, movement, "rb");
  OFFSET(state, movement, "state");
  OFFSET(bias, movement, "offsetBias");
  OFFSET(flight, movement, "flyingOffset");
  OFFSET(refresh, movement, "nextGetSpeedTime");
  OFFSET(speed, movement, "storedSpeed");
  OFFSET(dist, movement, "distanceToTarget");
  OFFSET(next, movement, "nextStepTime");
  OFFSET(ground, movement, "groundCheckInterval");
  OFFSET(turn, movement, "rotationSpeed");
  OFFSET(base, movement, "baseVelocity");
  OFFSET(velocity, movement, "desiredVelocity");
  OFFSET(rotation, movement, "desiredRotation");
  OFFSET(rotate, movement, "canRotate");
  OFFSET(target, enemy, "<target>k__BackingField");
  OFFSET(data, enemy, "<enemyData>k__BackingField");
  OFFSET(estate, enemy, "state");
  OFFSET(debuffs, enemy, "debuffs");
  OFFSET(flying, data, "isFlying");
  OFFSET(retreat, data, "isRunningFromPlayer");
  OFFSET(range, data, "minStayAtDistance");
#undef OFFSET
  ai.time = api.field(time, "time");
  ai.scale = api.field(time, "<timeScale>k__BackingField");
  ai.overtime = api.field(time, "finalSwarmTimer");
  if (!ai.time || !ai.scale || !ai.overtime)
    return false;
  uintptr_t pc;
  memcpy(&pc, mi, sizeof pc);
  if (pc - g_il2cpp->base >= g_il2cpp->text_size || (pc & 3))
    return false;
  ai.original = (void *)hook_arm64_replace(pc, (uintptr_t)steer);
  return ai.original != NULL;
}
