// Profile experiment, included by crowd.c. Only replace the candidate search.
// Stock game logic still selects targets, checks sight and deals damage.
#pragma once
static struct {
  void *manager, *buffer;
  void *(*make)(void *, uintptr_t);
  uintptr_t (*hold)(void *, bool);
  void *(*read)(uintptr_t);
  void (*drop)(uintptr_t);
  void (*store)(void *, void **, void *);
  int (*original)(Vec, float, void **, const void *);
  uintptr_t handle;
  unsigned hits, misses, matches, reused;
  Vec last_center;
  int last_tick, last_count;
  float last_radius;
  bool cached;
} target;
static uintptr_t stock_code(void *mi) {
  uintptr_t pc = 0;
  if (mi)
    memcpy(&pc, mi, sizeof pc);
  return pc - g_il2cpp->base < g_il2cpp->text_size && !(pc & 3) ? pc : 0;
}
static int search_snapshot(Vec p, float radius, void **result) {
  if (!running || !owned || query_tick < 0 || !result || !(radius >= 0))
    return -1;
  int tick;
  api.sget(api.tick, &tick);
  if (tick != query_tick)
    return -1;
  // Share an exact repeated query only within the same simulation snapshot.
  if (target.cached && target.last_tick == tick && radius == target.last_radius &&
      !memcmp(&p, &target.last_center, sizeof p)) {
    *result = target.read(target.handle);
    target.reused++;
    return target.last_count;
  }
  target.cached = false;
  void *manager = NULL;
  api.sget(target.manager, &manager);
  void *list = ref(manager, api.list), *items = ref(list, api.items);
  if (!items)
    return -1;
  int size;
  memcpy(&size, (char *)list + api.size, sizeof size);
  if (size <= 0 || size > CROWD_MAX)
    return -1;
  if (!target.handle) {
    // Separate storage leaves the game's last PhysX result and cache intact.
    void *base = NULL;
    api.sget(target.buffer, &base);
    if (!base)
      return -1;
    uintptr_t cap;
    memcpy(&cap, (char *)base + 24, 8);
    if (cap != CROWD_MAX + 1)
      return -1;
    void *copy = target.make(api.klass(base), cap);
    if (!copy || !(target.handle = target.hold(copy, false)))
      return -1;
  }
  void *array = target.read(target.handle);
  if (!array)
    return -1;
  int ids[CROWD_MAX];
  int n = ob_enemy_sphere_query(tick, p.x, p.y, p.z, radius, ids, CROWD_MAX);
  if (n < 0)
    return -1;
  int count = 0;
  void **dst = (void **)((char *)array + 32);
  for (int j = 0; j < n; j++) {
    if ((unsigned)ids[j] >= (unsigned)size)
      return -1;
    void *coll = ref(ref(items, 32 + 8 * ids[j]), api.collider);
    void *native = ref(coll, api.native);
    if (!native)
      return -1;
    if (api.enabled(native)) {
      if (dst[count] != coll)
        target.store(array, dst + count, coll);
      count++;
    }
  }
  target.last_center = p;
  target.last_radius = radius;
  target.last_tick = tick;
  target.last_count = count;
  target.cached = true;
  *result = array;
  return count;
}
static int stock_radius(Vec p, float radius, void **result, const void *info) {
  int n = search_snapshot(p, radius, result);
  if (n < 0) {
    target.cached = false;
    target.misses++;
    return target.original(p, radius, result, info);
  }
  target.hits++;
  target.matches += n;
  return n;
}
static void stock_target_init(void *manager, void *cls, void *(*method)(void *, const char *, int)) {
  if (!cls)
    return;
  target.manager = api.field(manager, "Instance");
  target.buffer = api.field(cls, "enemyBuffer");
  target.make = (void *)so_sym(g_il2cpp, "il2cpp_array_new_specific");
  target.store = (void *)so_sym(g_il2cpp, "il2cpp_gc_wbarrier_set_field");
  target.hold = (void *)so_sym(g_il2cpp, "il2cpp_gchandle_new");
  target.read = (void *)so_sym(g_il2cpp, "il2cpp_gchandle_get_target");
  target.drop = (void *)so_sym(g_il2cpp, "il2cpp_gchandle_free");
  uintptr_t pc = stock_code(method(cls, "GetEnemiesInRadius", 3));
  if (pc && target.manager && target.buffer && target.make && target.store && target.hold && target.read &&
      target.drop)
    target.original = (void *)hook_arm64_replace(pc, (uintptr_t)stock_radius);
  REPORT("[stock] targeting=%d\n", !!target.original);
}
