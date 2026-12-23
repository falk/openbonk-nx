// Included by crowd.c. Only sample active flying pursuers in native crowds.
#include "wall_cache.h"
static struct {
  int id, climbing, flags;
  float (*original)(void *, const void *);
  WallProbe probes[1024];
  uint32_t tick;
#ifdef SD_LOG
  uint64_t elapsed;
  unsigned hits, checks, misses;
#endif
} wall;

#define GET(type, obj, off) (*(type *)((char *)(obj) + (off)))
static float climb_check(void *self, const void *info) {
  void *e = ref(self, ai.owner), *data = ref(e, ai.data);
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
static bool setup_wall(void *movement, void *enemy, void *mi) {
  wall.id = member(enemy, "<id>k__BackingField");
  wall.flags = member(enemy, "enemyFlag");
  wall.climbing = member(movement, "isClimbing");
  if (!mi || !wall.id || !wall.flags || !wall.climbing)
    return false;
  uintptr_t pc;
  memcpy(&pc, mi, sizeof pc);
  if (pc - g_il2cpp->base >= g_il2cpp->text_size || (pc & 3))
    return false;
  wall.original = (void *)hook_arm64_replace(pc, (uintptr_t)climb);
  return wall.original != NULL;
}
