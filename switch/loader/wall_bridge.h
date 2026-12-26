// Included by crowd.c. Only sample active flying pursuers in native crowds.
#include "wall_cache.h"
static struct {
  int id, climbing, flags;
  int next_check;
  const float *time;
  unsigned verified;
  float (*original)(void *, const void *);
  WallProbe probes[1024];
  uint32_t tick;
#ifdef SD_LOG
  uint64_t elapsed;
  unsigned hits, checks, misses, cooldowns;
#endif
} wall;

#define GET(type, obj, off) (*(type *)((char *)(obj) + (off)))
static float climb_check(void *self, const void *info) {
  void *e = ref(self, ai.owner);
  // Both games return zero here. Stock still casts for active climbers,
  // even before the deadline. Keep those and all due checks on the old path.
  if (running && !ai.failed && e && wall.time && !GET(bool, self, wall.climbing) &&
      GET(float, self, wall.next_check) > *wall.time) {
    // A positive probe needs the usual eligibility checks and invalidation,
    // including when two enemies share a slot.
    if (!owned || wall.probes[GET(uint32_t, e, wall.id) % 1024].velocity == 0) {
      if (wall.verified < 256) {
        float deadline = GET(float, self, wall.next_check);
        float result = wall.original(self, info);
        if (result != 0 || GET(bool, self, wall.climbing) || GET(float, self, wall.next_check) != deadline)
          wall.time = NULL;
        else
          wall.verified++;
        return result;
      }
#ifdef SD_LOG
      wall.cooldowns++;
#endif
      return 0;
    }
  }
  void *data = ref(e, ai.data);
  if (!running || !owned || ai.failed || !e || !data || GET(int, self, ai.state) ||
      GET(int, e, ai.estate) || GET(int, e, wall.flags) || !GET(bool, data, ai.flying) ||
      GET(bool, data, ai.retreat) || GET(float, data, ai.range) > 0)
    return wall.original(self, info);
  uint32_t id = GET(uint32_t, e, wall.id);
  WallProbe *probe = wall.probes + (id % 1024);
  // Unity owns the check cadence for starting a climb. Only reuse a
  // continuation after the game has confirmed it on the preceding call.
  if (!GET(bool, self, wall.climbing)) {
    probe->velocity = 0;
    return wall.original(self, info);
  }
  void *body = ref(ref(self, ai.body), api.native), *target = ref(ref(e, ai.target), api.native);
  if (!body || !target) {
    probe->velocity = 0;
    return wall.original(self, info);
  }
  Vec p, t;
  api.position(body, &p);
  api.position(target, &t);
  Vec d = {t.x - p.x, 0, t.z - p.z};
  float length = distance3(d);
  if (length > 1e-5f) {
    d.x /= length;
    d.z /= length;
  }
  if (reuse_probe(probe, id, wall.tick, p, d)) {
#ifdef WALL_COMPARE
    if (use_original) {
      float v = wall.original(self, info);
      wall.checks++;
      if (v != probe->velocity || !GET(bool, self, wall.climbing)) {
        wall.misses++;
        probe->velocity = 0;
      }
      return v;
    }
#endif
#ifdef SD_LOG
    wall.hits++;
#endif
    return probe->velocity;
  }
  float v = wall.original(self, info);
  *probe = (WallProbe){p, d, id, wall.tick, GET(bool, self, wall.climbing) ? v : 0};
  return v;
}
#undef GET
static float climb(void *self, const void *info) {
#ifdef SD_LOG
  u64 start = armGetSystemTick();
#endif
  float result = climb_check(self, info);
#ifdef SD_LOG
  wall.elapsed += armGetSystemTick() - start;
#endif
  return result;
}
static bool setup_wall(void *movement, void *enemy, void *time, void *mi) {
  wall.id = member(enemy, "<id>k__BackingField");
  wall.flags = member(enemy, "enemyFlag");
  wall.climbing = member(movement, "isClimbing");
  if (!mi || !wall.id || !wall.flags || !wall.climbing)
    return false;
  uintptr_t pc;
  memcpy(&pc, mi, sizeof pc);
  if (pc - g_il2cpp->base >= g_il2cpp->text_size || (pc & 3))
    return false;
  // The static clock advances on Update, independently of physics ticks.
  // If either field is unavailable the existing wall hook still works.
  wall.next_check = member(movement, "nextClimbCheckTime");
  void *(*statics)(void *) = (void *)so_sym(g_il2cpp, "il2cpp_class_get_static_field_data");
  const char *base = statics ? statics(time) : NULL;
  int offset = api.offset(ai.time);
  if (base && offset >= 0 && offset <= 4096 && !(offset & 3) && wall.next_check && !(wall.next_check & 3))
    wall.time = (const float *)(base + offset);
  wall.original = (void *)hook_arm64_replace(pc, (uintptr_t)climb);
  return wall.original != NULL;
}
