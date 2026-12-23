// Native versions of three small scripts that run on many objects per frame in
// a fight: LookAtCamera, DamageNumbers and EnemyDissolve. The arithmetic and
// its order follow the 0.1.45 build. Every script predicts its result and is
// compared with the original 512 times before it takes over.
#pragma GCC optimize("fp-contract=off") // fused operations would round differently
#include "config.h"
#include "so_util.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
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

extern so_module *g_il2cpp, *g_unity;
typedef struct {
  float x, y, z;
} Vec3;
typedef struct {
  float x, y, z, w;
} Quat;
typedef void (*Update)(void *, const void *);
typedef struct {
  const char *name;
  Update original;
  int checks;
  bool bad;
} Script;
enum { CHECKS = 512, NATIVE = 0x10, OWNER = 0x20, COMPONENTS = 0x20 };
static Script look = {.name = "LookAtCamera"}, number = {.name = "DamageNumbers"}, rtp = {.name = "ReturnToPool"};
static Update dissolve_update, dissolve_start;
static int look_target, look_invert, look_flat;
static int n_started, n_scale, n_speed, n_dir, n_desired, d_active, rtp_until;
static const float *mytime_time;
static void (*get_position)(void *, Vec3 *), (*set_position)(void *, const Vec3 *);
static void (*get_scale)(void *, Vec3 *), (*set_scale)(void *, const Vec3 *);
static void (*get_rotation)(void *, Quat *), (*set_rotation)(void *, const Quat *);
static void (*look_rotation)(const Vec3 *, const Vec3 *, Quat *);
static float (*delta_time)(void);
static void (*set_enabled)(void *, bool);
static bool (*get_active_self)(void *);
static bool active = true;

#define AT(type, object, offset) (*(type *)((char *)(object) + (offset)))
static inline void *native_of(void *object) { return object ? AT(void *, object, NATIVE) : NULL; }
// Component -> GameObject -> first component, which is always the Transform.
// lean.c checks these offsets against Unity's own getter.
static inline void *transform_of(void *script) {
  void *component = native_of(script), *owner = component ? AT(void *, component, OWNER) : NULL;
  void *list = owner ? AT(void *, owner, COMPONENTS) : NULL;
  return list ? AT(void *, list, 8) : NULL;
}
static bool trusted(Script *s, bool same) {
  s->bad = !same;
  if (++s->checks == CHECKS || s->bad) {
    REPORT("[anim] %s matched=%d rejected=%d\n", s->name, s->checks - s->bad, s->bad);
    s->checks = CHECKS;
  }
  return same;
}

static void on_look(void *self, const void *info) {
  void *target = native_of(AT(void *, self, look_target)), *mine = transform_of(self);
  if (!active || look.bad || !target || !mine || AT(bool, self, look_flat)) {
    look.original(self, info);
    return;
  }
  Vec3 to, from;
  get_position(target, &to);
  get_position(mine, &from);
  Vec3 d = {to.x - from.x, to.y - from.y, to.z - from.z};
  if (AT(bool, self, look_invert))
    d = (Vec3){-d.x, -d.y, -d.z};
  bool turn = d.y * d.y + d.x * d.x + d.z * d.z > 0;
  Quat q = {0, 0, 0, 1};
  if (turn)
    look_rotation(&d, &(Vec3){0, 1, 0}, &q);
  if (look.checks < CHECKS) {
    look.original(self, info);
    if (turn) {
      Quat r;
      get_rotation(mine, &r);
      trusted(&look, fabsf(r.x * q.x + r.y * q.y + r.z * q.z + r.w * q.w) > .99999f);
    }
  } else if (turn)
    set_rotation(mine, &q);
}

// Mathf.Clamp01 as compiled: fmin with 1, then 0 for negative input.
static inline float clamp01(float t) { return t >= 0 ? fminf(t, 1) : 0; }
static void on_number(void *self, const void *info) {
  if (!AT(bool, self, n_started))
    return;
  void *mine = transform_of(self);
  if (!active || number.bad || !mine) {
    number.original(self, info);
    return;
  }
  float dt = delta_time(), speed = AT(float, self, n_speed), desired = AT(float, self, n_desired);
  Vec3 dir = AT(Vec3, self, n_dir), base = AT(Vec3, self, n_scale), p, s;
  get_position(mine, &p);
  p = (Vec3){p.x + dir.x * dt * speed, p.y + dir.y * dt * speed, p.z + dir.z * dt * speed};
  float slower = speed + (0.02f - speed) * clamp01(dt * 6);
  get_scale(mine, &s);
  float t = clamp01(dt * 10);
  s = (Vec3){s.x + (base.x * desired - s.x) * t, s.y + (base.y * desired - s.y) * t,
             s.z + (base.z * desired - s.z) * t};
  float smaller = desired + (1 - desired) * clamp01(dt * 4);
  if (number.checks < CHECKS) {
    number.original(self, info);
    Vec3 q, r;
    get_position(mine, &q);
    get_scale(mine, &r);
    float far = 1e-5f * (1 + fabsf(p.x) + fabsf(p.y) + fabsf(p.z)); // world to local and back
    trusted(&number, AT(float, self, n_speed) == slower && AT(float, self, n_desired) == smaller &&
                         !memcmp(&r, &s, sizeof s) && fabsf(q.x - p.x) < far && fabsf(q.y - p.y) < far &&
                         fabsf(q.z - p.z) < far);
    return;
  }
  set_position(mine, &p);
  AT(float, self, n_speed) = slower;
  set_scale(mine, &s);
  AT(float, self, n_desired) = smaller;
}

// Update returns at once unless a dissolve is running, and only StartDissolve
// begins one. Take idle ones off Unity's update list.
static void on_dissolve(void *self, const void *info) {
  void *component = native_of(self);
  if (component && !AT(bool, self, d_active)) {
    set_enabled(component, false);
    return;
  }
  dissolve_update(self, info);
}
static void on_dissolve_start(void *self, const void *info) {
  dissolve_start(self, info);
  void *component = native_of(self);
  if (component && AT(bool, self, d_active))
    set_enabled(component, true);
}

// ReturnToPool.Update only compares MyTime.time < returnTime until expiry.
// Skip IL2CPP overhead while unexpired; run original to release on expiry.
static void on_rtp(void *self, const void *info) {
  if (!active || rtp.bad || !mytime_time) {
    rtp.original(self, info);
    return;
  }
  if (*mytime_time < AT(float, self, rtp_until)) {
    if (rtp.checks < CHECKS) {
      rtp.original(self, info);
      void *component = native_of(self), *owner = component ? AT(void *, component, OWNER) : NULL;
      trusted(&rtp, owner != NULL && get_active_self(owner));
    }
    return;
  }
  rtp.original(self, info);
}

#ifdef ANIM_COMPARE
static u64 spent[2];
static unsigned count[2];
static void timed_look(void *self, const void *info) {
  u64 t = armGetSystemTick();
  on_look(self, info);
  spent[0] += armGetSystemTick() - t;
  count[0]++;
}
static void timed_number(void *self, const void *info) {
  u64 t = armGetSystemTick();
  on_number(self, info);
  spent[1] += armGetSystemTick() - t;
  count[1]++;
}
#define LOOK timed_look
#define NUMBER timed_number
#else
#define LOOK on_look
#define NUMBER on_number
#endif

static bool install(void) {
  void *(*domain)(void), *(*image)(const void *), *(*find)(void *, const char *, const char *);
  const void **(*assemblies)(void *, size_t *);
  void *(*method)(void *, const char *, int), *(*resolve)(const char *), *(*field)(void *, const char *);
  void *(*statics)(void *);
  int32_t (*offset)(void *);
#define LOAD(var, name)                                                                                      \
  if (!(var = (void *)so_sym(g_il2cpp, "il2cpp_" #name)))                                                    \
  return false
  if (!g_il2cpp || !g_il2cpp->rw_alias)
    return false;
  LOAD(domain, domain_get);
  LOAD(image, assembly_get_image);
  LOAD(find, class_from_name);
  LOAD(assemblies, domain_get_assemblies);
  LOAD(method, class_get_method_from_name);
  LOAD(resolve, resolve_icall);
  LOAD(field, class_get_field_from_name);
  LOAD(offset, field_get_offset);
  LOAD(statics, class_get_static_field_data);
#undef LOAD
#define ICALL(var, name)                                                                                     \
  if (!(var = resolve("UnityEngine." name)))                                                                 \
  return false
  ICALL(get_position, "Transform::get_position_Injected");
  ICALL(set_position, "Transform::set_position_Injected");
  ICALL(get_scale, "Transform::get_localScale_Injected");
  ICALL(set_scale, "Transform::set_localScale_Injected");
  ICALL(get_rotation, "Transform::get_rotation_Injected");
  ICALL(set_rotation, "Transform::set_rotation_Injected");
  ICALL(look_rotation, "Quaternion::LookRotation_Injected");
  ICALL(delta_time, "Time::get_deltaTime");
  ICALL(set_enabled, "Behaviour::set_enabled_Injected");
  ICALL(get_active_self, "GameObject::get_activeSelf_Injected");
#undef ICALL
  // The same reads lean.c verifies: owner, component list, first entry.
  const uint32_t *code = resolve("UnityEngine.Component::get_transform_Injected");
  if (!code || code[3] != 0xf9401013 || code[13] != 0xf9401268 || code[14] != 0xf9400513)
    return false;
  size_t n = 0;
  const void **a = assemblies(domain(), &n);
  void *cl = NULL, *cn = NULL, *cd = NULL, *cr = NULL, *ct = NULL;
  for (size_t i = 0; i < n && !(cl && cn && cd && cr && ct); i++) {
    void *im = image(a[i]);
    cl = cl ? cl : find(im, "", "LookAtCamera");
    cn = cn ? cn : find(im, "", "DamageNumbers");
    cd = cd ? cd : find(im, "", "EnemyDissolve");
    cr = cr ? cr : find(im, "", "ReturnToPool");
    ct = ct ? ct : find(im, "Assets.Scripts.Utility", "MyTime");
  }
#define FIELD(var, cls, name)                                                                                \
  ({                                                                                                         \
    void *f = (cls) ? field(cls, name) : NULL;                                                               \
    (var) = f ? offset(f) : 0;                                                                               \
    (var) >= 16;                                                                                             \
  })
#define HOOK(cls, name, fn)                                                                                  \
  ({                                                                                                         \
    void *m = method(cls, name, 0);                                                                          \
    uintptr_t pc = 0;                                                                                        \
    if (m)                                                                                                   \
      memcpy(&pc, m, sizeof pc);                                                                             \
    (void *)(pc - g_il2cpp->base < g_il2cpp->text_size && !(pc & 3)                                          \
                 ? hook_arm64_replace(pc, (uintptr_t)(fn))                                                   \
                 : 0);                                                                                       \
  })
  if (FIELD(look_target, cl, "target") && FIELD(look_invert, cl, "invert") && FIELD(look_flat, cl, "xzOnly"))
    look.original = HOOK(cl, "Update", LOOK);
  if (FIELD(n_started, cn, "started") && FIELD(n_scale, cn, "defaultScale") && FIELD(n_speed, cn, "speed") &&
      FIELD(n_dir, cn, "moveDir") && FIELD(n_desired, cn, "desiredScale"))
    number.original = HOOK(cn, "Update", NUMBER);
  if (FIELD(d_active, cd, "isDissolving")) {
    // Parking needs the start hook, so install that one first.
    dissolve_start = HOOK(cd, "StartDissolve", on_dissolve_start);
    if (dissolve_start)
      dissolve_update = HOOK(cd, "Update", on_dissolve);
  }
  if (cr && ct && FIELD(rtp_until, cr, "returnTime")) {
    void *tf = field(ct, "time"), *sd = statics(ct);
    if (tf && sd) {
      mytime_time = (const float *)((const char *)sd + offset(tf));
      rtp.original = HOOK(cr, "Update", on_rtp);
    }
  }
  REPORT("[anim] installed look=%d number=%d dissolve=%d rtp=%d speed=%x desired=%x\n", !!look.original,
         !!number.original, !!dissolve_update, !!rtp.original, n_speed, n_desired);
  return true;
}

// On UnityMain between player loops.
void ob_anim(int playing) {
  static bool tried;
  if (playing && !tried) {
    tried = true;
    install();
  }
#ifdef ANIM_COMPARE
  static u64 start;
  static unsigned frames, block;
  if (!playing || look.checks < CHECKS || number.checks < CHECKS)
    return;
  u64 now = armGetSystemTick();
  if (!start) {
    start = now;
    spent[0] = spent[1] = count[0] = count[1] = frames = 0;
  }
  frames++;
  if (armTicksToNs(now - start) < 1000000000ull)
    return;
  REPORT("[anim] native=%d frames=%u ms=%.3f look_ns=%.0f number_ns=%.0f looks=%.1f numbers=%.1f\n", active, frames,
         armTicksToNs(now - start) / 1e6 / frames, count[0] ? (double)armTicksToNs(spent[0]) / count[0] : 0,
         count[1] ? (double)armTicksToNs(spent[1]) / count[1] : 0, (double)count[0] / frames,
         (double)count[1] / frames);
  spent[0] = spent[1] = count[0] = count[1] = frames = 0;
  block++;
  active = !(block % 4 == 1 || block % 4 == 2);
  start = now;
#endif
}
