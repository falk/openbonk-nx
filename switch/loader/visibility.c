// Called on UnityMain after the player loop. Keep managed references in
// IL2CPP handles, and only cache metadata for the lifetime of the player.
#include "config.h"
#include "log.h"
#include "so_util.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#ifdef SD_LOG
#include <netinet/in.h>
#include <switch.h>
#define VIEW_LOG(fmt, value)                                                                                 \
  do {                                                                                                       \
    log_printf(fmt, value);                                                                                  \
    if (__nxlink_host.s_addr)                                                                                \
      printf(fmt "\n", value);                                                                               \
  } while (0)
#endif

extern so_module *g_il2cpp;
static void *(*invoke)(const void *, void *, void **, void **);
static void *(*unbox)(void *);
static uintptr_t (*retain)(void *, bool);
static void *(*target)(uintptr_t);
static void (*release)(uintptr_t);
static void *(*current)(void);
// Unity 2023.2 ARM64 Camera bindings. The managed layerCullDistances
// property is stripped in this player, but the engine registers its icalls.
typedef struct {
  float *data;
  int length, flags;
} LayerSpan;
static void (*get_layers)(void *, LayerSpan *);
static void (*set_layers)(void *, LayerSpan *);
static void (*field_get)(void *, void *, void *);
static void *cached_ptr;
static float saved_layer, applied_layer;
static bool changed_layer;

static void resolve_layers(void *module) {
  void *(*icall)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
  void *(*find)(void *, const char *, const char *) = (void *)so_sym(g_il2cpp, "il2cpp_class_from_name");
  void *(*field)(void *, const char *) = (void *)so_sym(g_il2cpp, "il2cpp_class_get_field_from_name");
  field_get = (void *)so_sym(g_il2cpp, "il2cpp_field_get_value");
#ifdef SD_LOG
  if (icall) {
    int (*thread_mode)(void) = icall("UnityEngine.SystemInfo::GetRenderingThreadingMode");
    if (thread_mode)
      VIEW_LOG("[view] threading=%d", thread_mode());
  }
#endif
  if (!icall || !field || !field_get || !find)
    return;
  void *object = find(module, "UnityEngine", "Object");
  if (!object)
    return;
  cached_ptr = field(object, "m_CachedPtr");
  get_layers = icall("UnityEngine.Camera::GetLayerCullDistances_Injected");
  set_layers = icall("UnityEngine.Camera::SetLayerCullDistances_Injected");
}

static void object_range(void *cam, int limit) {
  if (!cached_ptr || !get_layers || !set_layers || !cam)
    return;
  void *native = NULL;
  field_get(cam, cached_ptr, &native);
  if (!native)
    return;
  float distances[32] = {0};
  LayerSpan span = {distances, 32, 0};
  get_layers(native, &span);
  if (span.data != distances || span.length != 32 || span.flags)
    return;
  // Preserve all other layers and never extend a shorter in-game range.
  enum { ObjectLayer = 12 };
  float now = distances[ObjectLayer];
  if (!isfinite(now) || now < 0)
    return;
  if (!changed_layer || now != applied_layer) {
    saved_layer = now;
    changed_layer = false;
  }
  float desired = saved_layer;
  if (limit >= 80 && limit <= 800 && (!saved_layer || limit < saved_layer))
    desired = (float)limit;
  if (now == desired)
    return;
  distances[ObjectLayer] = desired;
  set_layers(native, &span);
  applied_layer = desired;
  changed_layer = desired != saved_layer;
#ifdef SD_LOG
  VIEW_LOG("[view] objects=%.0f", desired);
#endif
}

static const void *get_depth, *set_depth;
static const void *camera, *get_far, *set_far, *fog, *mode, *density, *end;

static bool resolve(void) {
  void *(*domain)(void);
  const void **(*assemblies)(void *, size_t *);
  void *(*image)(const void *);
  void *(*find)(void *, const char *, const char *);
  const void *(*method)(void *, const char *, int);
#define LOAD(dst, name)                                                                                      \
  if (!(dst = (void *)so_sym(g_il2cpp, "il2cpp_" #name)))                                                    \
  return false
  LOAD(domain, domain_get);
  LOAD(assemblies, domain_get_assemblies);
  LOAD(image, assembly_get_image);
  LOAD(find, class_from_name);
  LOAD(method, class_get_method_from_name);
  LOAD(invoke, runtime_invoke);
  LOAD(unbox, object_unbox);
  LOAD(current, thread_current);
  LOAD(retain, gchandle_new);
  LOAD(target, gchandle_get_target);
  LOAD(release, gchandle_free);
#undef LOAD
  if (!current())
    return false;
  size_t count = 0;
  const void **items = assemblies(domain(), &count);
  for (size_t i = 0; i < count; ++i) {
    void *module = image(items[i]);
    void *cam = find(module, "UnityEngine", "Camera");
    if (!cam)
      continue;
    void *settings = find(module, "UnityEngine", "RenderSettings");
    if (!settings)
      continue;
    resolve_layers(module);
    camera = method(cam, "get_main", 0);
    get_depth = method(cam, "get_depthTextureMode", 0);
    set_depth = method(cam, "set_depthTextureMode", 1);
    get_far = method(cam, "get_farClipPlane", 0);
    set_far = method(cam, "set_farClipPlane", 1);
    fog = method(settings, "get_fog", 0);
    mode = method(settings, "get_fogMode", 0);
    density = method(settings, "get_fogDensity", 0);
    end = method(settings, "get_fogEndDistance", 0);
    return camera && get_far && set_far && fog && mode && density && end;
  }
  return false;
}

static void *read_value(const void *prop, void *target) {
  void *error = NULL;
  void *value = invoke(prop, target, NULL, &error);
  return value && !error ? unbox(value) : NULL;
}

static uintptr_t held;
static float original, applied;
static bool changed_far, changed_depth, depth_required;

// Only change a plain Depth request. Leave DepthNormals, MotionVectors and
// combined modes alone. This never disables depth testing or depth writes.
static bool write_depth(void *cam, int mode_value) {
  void *error = NULL;
  void *args[] = {&mode_value};
  invoke(set_depth, cam, args, &error);
#ifdef SD_LOG
  if (!error)
    VIEW_LOG("[view] depth=%d", mode_value);
#endif
  return !error;
}

static bool set_distance(void *cam, float value) {
  void *error = NULL;
  void *args[] = {&value};
  invoke(set_far, cam, args, &error);
#ifdef SD_LOG
  if (!error)
    VIEW_LOG("[view] far=%.1f", value);
#endif
  return !error;
}

// Never overwrite a camera change made by the game.
static void restore(void) {
  if (!held)
    return;
  void *cam = target(held);
  if (changed_layer)
    object_range(cam, 0);
  changed_layer = false;
  if (cam && changed_far) {
    float *value = read_value(get_far, cam);
    if (value && *value == applied)
      set_distance(cam, original);
  }
  if (cam && changed_depth) {
    int *value = read_value(get_depth, cam);
    if (value && *value == 0)
      write_depth(cam, 1);
  }
  changed_far = changed_depth = depth_required = false;
  release(held);
  held = 0;
}

static float fog_limit(void) {
  uint8_t *enabled = read_value(fog, NULL);
  if (!enabled || !*enabled)
    return INFINITY;
  int *kind = read_value(mode, NULL);
  if (!kind)
    return INFINITY;
  if (*kind == 1) {
    float *distance = read_value(end, NULL);
    if (distance && *distance > 0)
      return *distance;
  } else if (*kind == 3) {
    // exp(-(density * z)^2) < 0.01 for density * z >= 2.15.
    float *d = read_value(density, NULL);
    if (d && *d > 0)
      return ceilf(2.15f / *d);
  }
  return INFINITY;
}

void ob_visibility(int playing) {
  static int wait, ready;
  static int options;
  int requested = (config.fog_cull ? 1 : 0) | (config.skip_depth_texture ? 2 : 0);
  if (config.object_distance >= 80 && config.object_distance <= 800)
    requested |= config.object_distance << 2;
  if (options != requested) {
    wait = 0;
    options = requested;
  }
  if (!playing || !requested) {
    wait = 0;
    restore();
    return;
  }
  if (ready < 0)
    return;
  if (wait) {
    --wait;
    return;
  }
  wait = 29;
  if (!ready) {
    ready = g_il2cpp && resolve() ? 1 : -1;
    if (ready < 0) {
      log_printf("[view] camera API unavailable");
      return;
    }
  }
  void *error = NULL;
  void *cam = invoke(camera, NULL, NULL, &error);
  if (error || !cam) {
    restore();
    return;
  }
  if (held && target(held) != cam)
    restore();
  if (!held) {
    held = retain(cam, false);
    if (!held)
      return;
  }
  if (changed_layer || config.object_distance)
    object_range(cam, config.object_distance);
  if (!config.skip_depth_texture)
    depth_required = false;
  if (!depth_required && get_depth && set_depth && (config.skip_depth_texture || changed_depth)) {
    int *mode_now = read_value(get_depth, cam);
    if (mode_now) {
      // Post-processing may re-enable depth. Do not fight the engine on
      // every poll. Retry only after a camera, gameplay or option change.
      if (changed_depth && *mode_now != 0) {
        changed_depth = false;
        depth_required = true;
#ifdef SD_LOG
        VIEW_LOG("[view] depth=%d", *mode_now);
#endif
      } else if (*mode_now == 1 && config.skip_depth_texture)
        changed_depth = write_depth(cam, 0);
      else if (changed_depth && !config.skip_depth_texture && write_depth(cam, 1))
        changed_depth = false;
    }
  }
  if (config.fog_cull || changed_far) {
    float *value = read_value(get_far, cam);
    if (value) {
      float current_far = *value;
      if (!changed_far || current_far != applied) {
        changed_far = false;
        original = current_far;
      }
      float desired = config.fog_cull ? fminf(original, fmaxf(100.f, fog_limit())) : original;
      if (current_far != desired && set_distance(cam, desired)) {
        applied = desired;
        changed_far = applied != original;
      }
    }
  }
  if (!changed_layer && !changed_depth && !changed_far && !depth_required)
    restore();
}
