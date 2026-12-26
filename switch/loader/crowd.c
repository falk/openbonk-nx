// Run on UnityMain at the end of EnemyManager.FixedUpdate. Never retain object
// addresses across callbacks: enemies, their bodies and colliders are pooled.
#include "so_util.h"
#include <switch.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#ifdef SD_LOG
#include <netinet/in.h>
#define REPORT(...)                                                                                          \
  do {                                                                                                       \
    if (__nxlink_host.s_addr)                                                                                \
      printf(__VA_ARGS__);                                                                                   \
  } while (0)
#else
#define REPORT(...) ((void)0)
#endif
extern so_module *g_il2cpp;
#include "crowd_solver.h"
static struct {
  void *(*klass)(void *);
  void *(*field)(void *, const char *);
  int32_t (*offset)(void *);
  void (*sget)(void *, void *);
  void *tick, *paused;
  int list, items, size, rb, collider, native;
  bool (*ignored)(int, int);
  void (*ignore)(int, int, bool);
  bool (*kinematic)(void *), (*enabled)(void *), (*trigger)(void *);
  void (*position)(void *, Vec *), (*velocity)(void *, Vec *), (*center)(void *, Vec *),
      (*write)(void *, const Vec *);
  float (*radius)(void *), (*height)(void *), (*mass)(void *), (*dt)(void);
  int (*axis)(void *);
  void (*original)(void *, const void *);
} api;
static int member(void *type, const char *name) {
  void *f = type ? api.field(type, name) : NULL;
  if (!f)
    return 0;
  int off = api.offset(f);
  return off >= 16 && off <= 4096 ? off : 0;
}
static void *ref(void *obj, int off) {
  void *value = NULL;
  if (obj && off)
    memcpy(&value, (char *)obj + off, sizeof value);
  return value;
}
static bool running;
#if defined(CROWD_COMPARE) || defined(WALL_COMPARE)
static bool use_original;
#endif
#include "pursuit_bridge.h"
static CrowdScratch scratch;
static Body bodies[CROWD_MAX];
static int body_to_buf[CROWD_MAX];
static int query_tick = -1;

static bool owned;
#ifdef SD_LOG
static int ticks, active;
static unsigned long long pairs, total_ns, manager_ns, solver_ns;
extern void pthr_cpu_report(char *, size_t, int);
#endif
#include "wall_bridge.h"
enum { ENEMY_LAYER = 6 };

static void restore_contacts(void) {
  query_tick = -1;
  if (owned) {
    memset(wall.probes, 0, sizeof wall.probes);
    api.ignore(ENEMY_LAYER, ENEMY_LAYER, false);
    owned = false;
  }
}

// Fast NEON sphere-vs-capsule query over the current tick's active enemies.
// Returns -1 when native crowd data is unavailable for this tick so C# falls back to PhysX.
int ob_enemy_sphere_query(int tick, float cx, float cy, float cz, float radius, int *out_idx, int max_out) {
  if (!running || !owned || query_tick != tick || scratch.count <= 0)
    return -1;
  int n = crowd_sphere_query(&scratch, scratch.count, cx, cy, cz, radius, out_idx, max_out);
  for (int i = 0; i < n; i++)
    out_idx[i] = body_to_buf[out_idx[i]];
  return n;
}
#ifdef OB_STOCK_PROBE
#include "stock_target.h"
#include "stock_orbs.h"
#endif
static bool simulate(void *manager) {
  void *list = ref(manager, api.list);
  if (!list)
    return false;
  if (!api.items || !api.size) {
    api.items = member(api.klass(list), "_items");
    api.size = member(api.klass(list), "_size");
  }
  if (!api.size || !api.items)
    return false;
  int n;
  memcpy(&n, (char *)list + api.size, 4);
  void *array = ref(list, api.items);
  if (!array || n < (owned ? 32 : 48) || n > CROWD_MAX)
    return false;
  uintptr_t capacity;
  memcpy(&capacity, (char *)array + 24, 8);
  if (capacity < (uintptr_t)n)
    return false;
#if defined(CROWD_COMPARE) || defined(WALL_COMPARE)
  // Alternate complete ten-second blocks in a balanced ABBA sequence.
  static u64 full;
  static int previous = -1;
  if (!full && n >= 295)
    full = armGetSystemTick();
  if (full) {
#ifdef WALL_COMPARE
    if (previous < 0)
      REPORT("[comparison] walls\n");
#endif
    int phase = armTicksToNs(armGetSystemTick() - full) / 10000000000ull;
    if (previous != phase) {
      previous = phase;
      use_original = phase % 4 == 1 || phase % 4 == 2;
      REPORT("[phase] block=%d native=%d n=%d\n", phase, !use_original, n);
    }
#ifdef CROWD_COMPARE
    if (use_original)
      return false;
#endif
  }
#endif
  if (!owned && api.ignored(ENEMY_LAYER, ENEMY_LAYER))
    return false;
  void *handles[CROWD_MAX];
  int used = 0;
  for (int i = 0; i < n; i++) {
    void *e = ref(array, 32 + 8 * i);
    void *rb = ref(ref(e, api.rb), api.native), *cc = ref(ref(e, api.collider), api.native);
    if (!rb || !cc)
      return false;
    if (!api.enabled(cc) || api.trigger(cc))
      continue;
    if (api.axis && api.axis(cc) != 1)
      return false;
    Vec center = {0};
    if (api.center) {
      api.center(cc, &center);
      if (center.x != 0 || center.z != 0)
        return false;
    }
    Body *b = &bodies[used];
    b->radius = api.radius(cc);
    b->half = api.height(cc) * .5f - b->radius;
    if (b->half < 0)
      b->half = 0;
    api.position(rb, &b->p);
    b->p.y += center.y;
    api.velocity(rb, &b->v);
    b->inv_mass = api.kinematic(rb) ? 0 : 1.f / api.mass(rb);
    body_to_buf[used] = i;
    handles[used++] = rb;
  }
  if (used < 2)
    return false;
  float dt = api.dt();
#ifdef SD_LOG
  u64 begin = armGetSystemTick();
#endif
  bool solved = crowd_step(&scratch, bodies, used, dt);
#ifdef SD_LOG
  solver_ns += armTicksToNs(armGetSystemTick() - begin);
#endif
  if (!solved)
    return false;
  if (!owned) {
    api.ignore(ENEMY_LAYER, ENEMY_LAYER, true);
    owned = api.ignored(ENEMY_LAYER, ENEMY_LAYER);
    if (!owned)
      return false;
  }
  for (int i = 0; i < used; i++) {
    if (bodies[i].inv_mass && memcmp(&scratch.saved[i], &bodies[i].v, sizeof(Vec)))
      api.write(handles[i], &bodies[i].v);
    handles[i] = NULL;
  }
#ifdef SD_LOG
  pairs += scratch.pairs;
#endif
  return true;
}
static void fixed(void *manager, const void *info) {
  int now = 0;
#ifdef SD_LOG
  u64 begin = armGetSystemTick();
#endif
  wall.tick++;
  api.original(manager, info);
#ifdef SD_LOG
  u64 elapsed = armGetSystemTick() - begin;
#endif
  api.sget(api.tick, &now);
  unsigned char paused = 0;
  api.sget(api.paused, &paused);

  static int last = -1;
  if (!running || paused || last == now)
    return;
  last = now;
#ifdef SD_LOG
  u64 start = armGetSystemTick();
  manager_ns += armTicksToNs(elapsed);
#endif
  if (!simulate(manager))
    restore_contacts();
  else {
    query_tick = now;
#ifdef SD_LOG
    active++;
#endif
  }
#ifdef SD_LOG
  total_ns += armTicksToNs(armGetSystemTick() - start);
  if (++ticks == 50) {
#ifdef OB_STOCK_PROBE
    stock_report();
#endif
    REPORT("[pursuit] checked=%u debuffed=%u native=%u fallback=%u failed=%u\n", ai.checked, ai.checked_debuffs, ai.hits, ai.skipped,
           ai.failed);
    REPORT("[crowd] active=%d pairs=%llu ms=%.3f\n", active, pairs / 50, total_ns / 5e7);
    REPORT("[wall] ms=%.3f reused=%u checked=%u different=%u cooldowns=%u verified=%u enabled=%d\n",
           armTicksToNs(wall.elapsed) / 5e7, wall.hits, wall.checks, wall.misses, wall.cooldowns,
           wall.verified, !!wall.time);
    wall.elapsed = wall.hits = wall.checks = wall.misses = wall.cooldowns = 0;
    char cpu[512];
    pthr_cpu_report(cpu, sizeof cpu, 6);
    REPORT("[fixed] manager_ms=%.3f solver_ms=%.3f bridge_ms=%.3f %s\n", manager_ns / 5e7,
           solver_ns / 5e7, (total_ns - solver_ns) / 5e7, cpu);
    manager_ns = solver_ns = 0;
    active = ticks = 0;
    pairs = total_ns = 0;
  }
#endif
}
static bool init(void) {
  void *(*domain)(void), *(*image)(const void *), *(*find)(void *, const char *, const char *);
  const void **(*assemblies)(void *, size_t *);
  void *(*method)(void *, const char *, int), *(*resolve)(const char *);
#define LOAD(var, name)                                                                                      \
  if (!(var = (void *)so_sym(g_il2cpp, "il2cpp_" #name)))                                                    \
  return false
  LOAD(domain, domain_get);
  LOAD(image, assembly_get_image);
  LOAD(find, class_from_name);
  LOAD(assemblies, domain_get_assemblies);
  LOAD(method, class_get_method_from_name);
  LOAD(resolve, resolve_icall);
  LOAD(api.field, class_get_field_from_name);
  LOAD(api.klass, object_get_class);
  LOAD(api.offset, field_get_offset);
  LOAD(api.sget, field_static_get_value);
  size_t n = 0;
  const void **a = assemblies(domain(), &n);
  void *mv = NULL, *data = NULL, *ice = NULL;
  void *m = NULL, *e = NULL, *t = NULL, *o = NULL;
  for (size_t i = 0; i < n; i++) {
    void *im = image(a[i]);
    if (!o)
      o = find(im, "UnityEngine", "Object");
    if (!m && (m = find(im, "Assets.Scripts.Managers", "EnemyManager"))) {
      mv = find(im, "Actors.Enemies", "EnemyMovementRb");
      data = find(im, "", "EnemyData");
      e = find(im, "Assets.Scripts.Actors.Enemies", "Enemy");
      t = find(im, "Assets.Scripts.Utility", "MyTime");
      ice = find(im, "Assets.Scripts.Game.Combat.EnemyDebuffs.Implementations", "DebuffIce");
    }
  }
  if (!m || !e || !t || !o)
    return false;
  api.tick = api.field(t, "tick");
  api.paused = api.field(t, "paused");
  if (!api.paused)
    api.paused = api.field(t, "<paused>k__BackingField");
  api.list = member(m, "enemyUpdateBuffer");
  api.rb = member(e, "rb");
  api.collider = member(e, "collider");
  api.native = member(o, "m_CachedPtr");
  REPORT("[crowd] offsets=%d,%d,%d,%d tick=%d pause=%d alias=%d\n", api.list, api.rb, api.collider,
         api.native, !!api.tick, !!api.paused, !!g_il2cpp->rw_alias);
  if (!api.list || !api.rb || !api.collider || !api.native || !api.tick || !api.paused)
    return false;
#define BIND(key, name)                                                                                      \
  if (!(api.key = resolve("UnityEngine." name))) {                                                           \
    REPORT("[crowd] missing " name "\n");                                                                    \
    return false;                                                                                            \
  }
  BIND(ignored, "Physics::GetIgnoreLayerCollision");
  BIND(ignore, "Physics::IgnoreLayerCollision");
  BIND(dt, "Time::get_fixedDeltaTime");
  BIND(position, "Rigidbody::get_position_Injected");
  BIND(velocity, "Rigidbody::get_velocity_Injected");
  BIND(write, "Rigidbody::set_velocity_Injected");
  BIND(mass, "Rigidbody::get_mass_Injected");
  BIND(kinematic, "Rigidbody::get_isKinematic_Injected");
  BIND(enabled, "Collider::get_enabled_Injected");
  BIND(trigger, "Collider::get_isTrigger_Injected");
  api.center = resolve("UnityEngine.CapsuleCollider::get_center_Injected");
  BIND(radius, "CapsuleCollider::get_radius_Injected");
  BIND(height, "CapsuleCollider::get_height_Injected");
  api.axis = resolve("UnityEngine.CapsuleCollider::get_direction_Injected");
  void *mi = method(m, "FixedUpdate", 0);
  if (!mi || !g_il2cpp->rw_alias)
    return false;
  uintptr_t pc;
  memcpy(&pc, mi, sizeof pc);
  if (pc - g_il2cpp->base >= g_il2cpp->text_size || (pc & 3))
    return false;
  api.original = (void *)hook_arm64_replace(pc, (uintptr_t)fixed);
  if (api.original && mv) {
    bool ok = setup_ai(mv, e, data, t, ice, method(mv, "FindNextPosition", 0),
                       resolve("UnityEngine.Quaternion::LookRotation_Injected"));
    REPORT("[pursuit] installed=%d\n", ok);
    if (ok) {
      bool hooked = setup_wall(mv, e, t, method(mv, "TryClimbWall", 0));
      REPORT("[wall] installed=%d\n", hooked);
      (void)hooked;
    }
  }
#ifdef OB_STOCK_PROBE
  for (size_t i = 0; api.original && i < n; ++i) {
    void *game = image(a[i]);
    if (find(game, "Assets.Scripts.Managers", "EnemyManager") != m)
      continue;
    if (!find(game, "", "XpOrbBatch")) {
      void *cls = find(game, "Assets.Scripts.Inventory__Items__Pickups.Weapons", "EnemyTargeting");
      stock_target_init(m, cls, method);
      bool batching = orb_init(game, a, n, image, find, method, resolve);
      REPORT("[stock] batching=%d\n", batching);
    }
    break;
  }
#endif
  return api.original != NULL;
}
void ob_crowd(int playing) {
  static bool tried;
#ifdef OB_STOCK_PROBE
  if (!playing && running)
    stock_leave();
#endif
  running = playing;
  if (!playing)
    restore_contacts();
  if (!playing || tried)
    return;
  tried = true;
  bool ok = init();
  REPORT("[crowd] ready=%d\n", ok);
  (void)ok;
}
