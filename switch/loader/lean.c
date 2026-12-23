// Native versions of two wasteful 0.1.45 scripts, with the same results.
//
// CameraFadeObject.OnFadeObject: one static event reaches every fadeable object
// in the map for each collider the camera touches. Each handler fetches its own
// GameObject wrapper only to find that it was not the one hit. Compare native
// pointers first and run the original just for the match.
//
// AndroidDeviceInput.Sample: four reflected Java calls per frame to read the
// controller state this loader already holds. Fill the static fields directly.
#include "config.h"
#include "so_util.h"
#include <stdbool.h>
#include <stddef.h>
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

extern so_module *g_il2cpp;
extern void bonk_snapshot(float axes[12], int *buttons);
extern void bonk_set_playing(int on);
typedef struct {
  float x, y;
} Vec2;
// Static fields of AndroidDeviceInput in declaration order. install() checks
// every offset against the metadata.
typedef struct {
  Vec2 move, look;
  uint8_t has_axes, has_look;
  Vec2 mouse;
  uint8_t captured, aim;
  int buttons, revision;
  void *activity;
  uint8_t unavailable;
} DeviceInput;
_Static_assert(offsetof(DeviceInput, mouse) == 0x14 && offsetof(DeviceInput, captured) == 0x1c &&
                   offsetof(DeviceInput, activity) == 0x28 && offsetof(DeviceInput, unavailable) == 0x30,
               "static layout");
static DeviceInput *device;
static void (*sample)(const void *);
static bool (*wants_capture)(const void *), (*focused)(void);
static Vec2 (*combine)(float, float, float, float, const void *), (*filter)(float, float, const void *);
static void (*fade)(void *, void *, const void *);
static int matched, mismatches;
static bool rejected;
enum { MATCHES = 120, NATIVE_POINTER = 0x10, OWNER = 0x20 };
// Test builds switch this to compare both paths in one run.
static bool active = true;
static bool playing_now;
static void (*send_mouse)(int, const void *);
#ifdef SD_LOG
static u64 input_ticks, fade_ticks;
static unsigned fade_calls, fade_hits;
#endif

static DeviceInput read_native(bool wants) {
  float a[12];
  DeviceInput d = {.activity = device->activity};
  bonk_snapshot(a, &d.buttons);
  if (!focused())
    return d;
  d.move = combine(a[0], a[1], a[2], a[3], NULL);
  d.look = filter(a[8], a[9], NULL);
  d.has_axes = a[10] != 0;
  d.has_look = a[11] != 0;
  d.captured = wants && a[6] != 0;
  // The loader has no mouse: a[4] and a[5] are always zero.
  d.aim = d.captured && a[7] != 0;
  return d;
}
static bool same(const DeviceInput *a, const DeviceInput *b) {
  return !memcmp(&a->move, &b->move, sizeof a->move) && !memcmp(&a->look, &b->look, sizeof a->look) &&
         a->has_axes == b->has_axes && a->has_look == b->has_look && a->mouse.x == b->mouse.x &&
         a->mouse.y == b->mouse.y && a->captured == b->captured && a->aim == b->aim &&
         a->buttons == b->buttons && a->revision == b->revision;
}
static void sample_input(const void *info) {
#ifdef SD_LOG
  u64 begin = armGetSystemTick();
#endif
  if (!active || rejected || matched < MATCHES || device->unavailable || !device->activity) {
    sample(info);
    if (!rejected && matched < MATCHES && !device->unavailable && device->activity) {
      // The original has just published this flag, so both see the same input.
      extern int bonk_playing(void);
      DeviceInput mine = read_native(bonk_playing());
      // A run without a mismatch is needed. Give up only if they keep coming.
      if (same(&mine, device))
        matched++;
      else {
        matched = 0;
        rejected = ++mismatches >= 10;
      }
      if (rejected || matched == MATCHES)
        REPORT("[lean] input matched=%d rejected=%d\n", matched, rejected);
    }
  } else {
    bool wants = wants_capture(NULL);
    bonk_set_playing(wants);
    *device = read_native(wants);
  }
#ifdef SD_LOG
  input_ticks += armGetSystemTick() - begin;
#endif
}

static void *native_of(void *object) {
  void *p = NULL;
  if (object)
    memcpy(&p, (char *)object + NATIVE_POINTER, sizeof p);
  return p;
}
// Update only ends a fade in progress. Take idle objects off Unity's update
// list, and put one back when the camera touches it. The script has no OnEnable
// or OnDisable, and the event reaches disabled scripts.
static int fading;
static void (*fade_update)(void *, const void *);
static void (*set_enabled)(void *, bool);
#ifdef SD_LOG
static unsigned fades_parked, fades_woken;
#endif
static void on_fade_update(void *self, const void *info) {
  void *component = native_of(self);
  if (component && !*((uint8_t *)self + fading)) {
    set_enabled(component, false);
#ifdef SD_LOG
    fades_parked++;
#endif
    return;
  }
  fade_update(self, info);
}

static void on_fade(void *self, void *hit, const void *info) {
#ifdef SD_LOG
  u64 begin = armGetSystemTick();
  fade_calls++;
#endif
  void *component = native_of(self), *target = native_of(hit), *owner = NULL;
  if (component)
    memcpy(&owner, (char *)component + OWNER, sizeof owner);
  // Leave destroyed objects to Unity's own comparison.
  if (!active || !component || !target || owner == target) {
#ifdef SD_LOG
    fade_hits++;
#endif
    fade(self, hit, info);
    if (fade_update && component && *((uint8_t *)self + fading)) {
      set_enabled(component, true);
#ifdef SD_LOG
      fades_woken++;
#endif
    }
  }
#ifdef SD_LOG
  fade_ticks += armGetSystemTick() - begin;
#endif
}

// FullMap.OnGenerationComplete detaches the map camera from the map screen, and
// nothing turns it off: it draws the whole level at 1024x1024 every frame. Only
// the map screen shows that picture. The game counts open map screens (FullMapUi
// OnEnable and OnDisable) before the frame is drawn, so follow that count.
static int map_camera, maps_open;
static void (*map_update)(void *, const void *), (*map_toggle)(void *, bool, const void *);
#ifdef SD_LOG
static unsigned map_frames;
#endif
static void follow_map(void *self) {
  static void *last;
  static int shown = -1;
  void *managed, *camera;
  int open, wanted;
  memcpy(&managed, (char *)self + map_camera, sizeof managed);
  memcpy(&open, (char *)self + maps_open, sizeof open);
  camera = native_of(managed);
  if (!camera)
    return;
  wanted = !active || open != 0;
#ifdef SD_LOG
  map_frames += wanted;
#endif
  if (camera == last && wanted == shown)
    return;
  set_enabled(camera, wanted);
  last = camera;
  shown = wanted;
}
static void on_map_update(void *self, const void *info) {
  map_update(self, info);
  follow_map(self);
}
static void on_map_toggle(void *self, bool on, const void *info) {
  map_toggle(self, on, info);
  follow_map(self);
}

// Component.transform and Component.gameObject. Unity locks a counter, checks
// the scripting handle and casts the result on every call. The wrapper is one
// strong handle away from the native object, and only UnityMain destroys it.
enum { COMPONENTS = 0x20, HANDLE = 0x18 };
typedef void *(*Getter)(void *, const void *);
static Getter unity_transform, unity_object;
// Each getter is compared with Unity's 4096 times before it is trusted.
typedef struct {
  int checks;
  bool bad;
} Trust;
static Trust transform_trust, object_trust;
#ifdef SD_LOG
static unsigned getter_calls, getter_slow;
#endif
static inline void *load(const void *p, int at) {
  void *v;
  memcpy(&v, (const char *)p + at, sizeof v);
  return v;
}
// The live managed wrapper, or NULL when Unity must create or reject it.
static inline void *wrapper(const void *native) {
  uintptr_t h = native ? (uintptr_t)load(native, HANDLE) : 0;
  if (!h || (h & 1)) // none yet, or a weak handle
    return NULL;
  void *managed = load((void *)h, 0);
  return managed && load(managed, NATIVE_POINTER) == native ? managed : NULL;
}
static inline void *fast_object(void *self) {
  void *component = native_of(self);
  return component ? wrapper(load(component, OWNER)) : NULL;
}
static inline void *fast_transform(void *self) {
  void *component = native_of(self), *owner = component ? load(component, OWNER) : NULL;
  void *list = owner ? load(owner, COMPONENTS) : NULL;
  // Entry 0 is always the Transform: {type, pointer}.
  return list ? wrapper(load(list, 8)) : NULL;
}
// No gameplay object uses OnMouse* callbacks, and Switch has no mouse. Skip
// Unity's per-frame legacy mouse raycast while in gameplay.
static void on_send_mouse(int skip_rt, const void *info) {
  if (active && playing_now)
    return;
  send_mouse(skip_rt, info);
}

static inline void *checked(void *mine, Getter original, Trust *t, void *self, const void *info) {
#ifdef SD_LOG
  getter_calls++;
#endif
  if (__builtin_expect(active && !t->bad && mine && t->checks >= 4096, 1))
    return mine;
#ifdef SD_LOG
  getter_slow++;
#endif
  void *theirs = original(self, info);
  if (mine && t->checks < 4096) {
    t->bad = mine != theirs;
    if (++t->checks == 4096 || t->bad)
      REPORT("[lean] lookups %s matched=%d rejected=%d\n", t == &object_trust ? "gameObject" : "transform",
             t->checks - t->bad, t->bad);
    if (t->bad)
      t->checks = 4096;
  }
  return theirs;
}
static void *get_transform(void *self, const void *info) {
  return checked(fast_transform(self), unity_transform, &transform_trust, self, info);
}
static void *get_object(void *self, const void *info) {
  return checked(fast_object(self), unity_object, &object_trust, self, info);
}

static bool install(void) {
  void *(*domain)(void), *(*image)(const void *), *(*find)(void *, const char *, const char *);
  const void **(*assemblies)(void *, size_t *);
  void *(*method)(void *, const char *, int), *(*resolve)(const char *);
  void *(*field)(void *, const char *), *(*statics)(void *);
  int32_t (*offset)(void *);
#define LOAD(var, name)                                                                                      \
  if (!(var = (void *)so_sym(g_il2cpp, "il2cpp_" #name))) {                                                  \
    REPORT("[lean] missing " #name "\n");                                                                    \
    return false;                                                                                            \
  }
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
  size_t n = 0;
  const void **a = assemblies(domain(), &n);
  void *input = NULL, *fader = NULL, *component = NULL, *map = NULL, *mouse = NULL;
  for (size_t i = 0; i < n && !(input && fader && component && map && mouse); i++) {
    void *im = image(a[i]);
    if (!component)
      component = find(im, "UnityEngine", "Component");
    if (!mouse)
      mouse = find(im, "UnityEngine", "SendMouseEvents");
    if (!map)
      map = find(im, "", "FullMap");
    if (!input)
      input = find(im, "", "AndroidDeviceInput");
    if (!fader)
      fader = find(im, "", "CameraFadeObject");
  }
  REPORT("[lean] classes input=%d fade=%d\n", !!input, !!fader);
  uintptr_t pc;
#define CODE(cls, name, args)                                                                                \
  ({                                                                                                         \
    void *m = method(cls, name, args);                                                                       \
    pc = 0;                                                                                                  \
    if (m)                                                                                                   \
      memcpy(&pc, m, sizeof pc);                                                                             \
    (void *)(pc - g_il2cpp->base < g_il2cpp->text_size && !(pc & 3) ? pc : 0);                               \
  })
  set_enabled = resolve("UnityEngine.Behaviour::set_enabled_Injected");
  // The Switch build of the game manages this camera itself (FullMap.cs).
  if (map && set_enabled && !field(map, "switchMapFrame")) {
    void *camera = field(map, "mapCamera"), *open = field(map, "mapsOpen");
    void *update = CODE(map, "Update", 0), *toggle = CODE(map, "OnMapToggle", 1);
    if (camera && open && update && toggle) {
      map_camera = offset(camera);
      maps_open = offset(open);
      map_toggle = (void *)hook_arm64_replace((uintptr_t)toggle, (uintptr_t)on_map_toggle);
      if (map_toggle)
        map_update = (void *)hook_arm64_replace((uintptr_t)update, (uintptr_t)on_map_update);
    }
  }
  // ldr x0, [x0, #0x20] in Component::get_gameObject confirms the owner slot.
  const uint32_t *get = resolve("UnityEngine.Component::get_gameObject_Injected");
  if (fader && get && get[1] == 0xf9401000) {
    void *at = CODE(fader, "OnFadeObject", 1);
    if (at)
      fade = (void *)hook_arm64_replace((uintptr_t)at, (uintptr_t)on_fade);
    // Parked objects depend on the handler above to wake them.
    void *f = field(fader, "fading"), *update = CODE(fader, "Update", 0);
    if (fade && f && update && set_enabled) {
      fading = offset(f);
      fade_update = (void *)hook_arm64_replace((uintptr_t)update, (uintptr_t)on_fade_update);
    }
  }
  // Confirm the layout from Unity's own getter: owner, component list, first
  // entry, handle and the strong handle's target, in that order.
  const uint32_t *tr = resolve("UnityEngine.Component::get_transform_Injected");
  static const struct {
    int at;
    uint32_t code;
  } reads[] = {{3, 0xf9401013}, {13, 0xf9401268}, {14, 0xf9400513}, {15, 0xf9400e60}, {18, 0xf9400000}};
  bool known = tr && get && get[1] == 0xf9401000;
  for (unsigned i = 0; known && i < sizeof reads / sizeof *reads; i++)
    if (tr[reads[i].at] != reads[i].code) {
      REPORT("[lean] getter word %d is %08x\n", reads[i].at, tr[reads[i].at]);
      known = false;
    }
  if (component && known) {
    void *t = CODE(component, "get_transform", 0), *g = CODE(component, "get_gameObject", 0);
    if (t && g) {
      unity_transform = (void *)hook_arm64_replace((uintptr_t)t, (uintptr_t)get_transform);
      unity_object = (void *)hook_arm64_replace((uintptr_t)g, (uintptr_t)get_object);
    }
  }
  if (input) {
    static const struct {
      const char *name;
      int at;
    } layout[] = {{"Move", 0},           {"Look", 8},           {"HasControllerAxes", 0x10},
                  {"HasControllerLook", 0x11}, {"MouseDelta", 0x14},  {"MouseCaptured", 0x1c},
                  {"MouseAim", 0x1d},    {"ControllerButtons", 0x20}, {"ControllerRevision", 0x24}};
    bool ok = true;
    for (unsigned i = 0; i < sizeof layout / sizeof *layout; i++) {
      char name[64];
      snprintf(name, sizeof name, "<%s>k__BackingField", layout[i].name);
      void *f = field(input, name);
      if (!f || offset(f) != layout[i].at) {
        REPORT("[lean] field %s at %d\n", layout[i].name, f ? offset(f) : -1);
        ok = false;
      }
    }
    // Only the Android build has these two. The Switch build reads the loader's
    // state itself, and its static block ends before them: filling the whole
    // struct there clears eight bytes of whatever object comes next.
    void *activity = field(input, "activity"), *unavailable = field(input, "unavailable");
    if (!activity || offset(activity) != offsetof(DeviceInput, activity) || !unavailable ||
        offset(unavailable) != offsetof(DeviceInput, unavailable))
      ok = false;
    wants_capture = CODE(input, "WantsPointerCapture", 0);
    combine = CODE(input, "CombineMovement", 2);
    filter = CODE(input, "FilterLook", 1);
    focused = resolve("UnityEngine.Application::get_isFocused");
    device = statics(input);
    void *at = CODE(input, "Sample", 0);
    REPORT("[lean] input fields=%d wants=%d combine=%d filter=%d focused=%d\n", ok, !!wants_capture,
           !!combine, !!filter, !!focused);
    if (ok && at && wants_capture && combine && filter && focused && device)
      sample = (void *)hook_arm64_replace((uintptr_t)at, (uintptr_t)sample_input);
  }
  if (mouse) {
    void *at = CODE(mouse, "DoSendMouseEvents", 1);
    if (at)
      send_mouse = (void *)hook_arm64_replace((uintptr_t)at, (uintptr_t)on_send_mouse);
  }
  REPORT("[lean] installed fade=%d park=%d map=%d input=%d lookups=%d mouse=%d\n", !!fade, !!fade_update, !!map_update, !!sample, unity_transform && unity_object, !!send_mouse);
  return fade || sample || send_mouse;
}

// On UnityMain between player loops.
void ob_lean(int playing) {
  static bool tried;
  playing_now = playing != 0;
  if (playing && !tried) {
    tried = true;
    install();
  }
#ifdef LEAN_COMPARE
  // Three-second blocks, original and native in turn.
  static u64 start;
  static unsigned loops;
  if (!playing || (matched < MATCHES && !rejected && sample))
    return;
  u64 now = armGetSystemTick();
  if (!start) {
    start = now;
    input_ticks = fade_ticks = fade_calls = fade_hits = getter_calls = getter_slow = loops = 0;
  }
  loops++;
  if (armTicksToNs(now - start) < 3000000000ull)
    return;
  REPORT("[lean] native=%d loops=%u input_us=%.1f fade_us=%.1f fade_calls=%.1f originals=%.2f lookups=%.0f slow=%.0f parked=%u woken=%u map=%.2f ms=%.3f\n", active, loops,
         armTicksToNs(input_ticks) / 1e3 / loops, armTicksToNs(fade_ticks) / 1e3 / loops,
         (double)fade_calls / loops, (double)fade_hits / loops, (double)getter_calls / loops, (double)getter_slow / loops, fades_parked, fades_woken, (double)map_frames / loops,
         armTicksToNs(now - start) / 1e6 / loops);
  input_ticks = fade_ticks = fade_calls = fade_hits = getter_calls = getter_slow = map_frames = loops = 0;
  active = !active;
  start = now;
#endif
}
