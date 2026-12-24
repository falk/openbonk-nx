// UnityMain only. Use existing mesh setters, with GC roots for pooled objects.
// No new MonoBehaviours, APK edits, shaders or copied game assets.
#pragma once
#include "stock_quads.h"
typedef struct {
  uintptr_t visual, transform, renderer;
  float born;
  uint32_t color;
  bool hidden, stopped;
} OrbSource;
static struct {
  void *(*invoke)(void *, void *, void **, void **);
  void *(*create)(void *);
  void *(*array)(void *, uintptr_t);
  void *(*type)(void *);
  void *(*reflect)(void *);
  void *mesh_class, *v3, *v2, *color, *index, *renderer_class;
  void *ctor, *dynamic, *verts, *uv, *colors, *normals, *triangles, *draw, *component, *transform, *material;
  void *stop, *play;
  void (*value)(void *, int, const void *);
  void (*echo)(void *, const void *);
  void (*camera)(void *, const void *);
  float (*time)(void);
  void (*position)(void *, Vec *), (*scale)(void *, Vec *), (*rotation)(void *, float *);
  bool (*active)(void *), (*enabled)(void *);
  void (*enable)(void *, bool);
  int ps, tier, colors_at[4], camera_field;
  uintptr_t mesh, arrays[5], mat;
  OrbSource sources[ORB_LIMIT];
  int count;
  unsigned drawn, frames, added;
  bool failed, ready;
} xp;
static void *orb_call(void *method, void *self, void **args) {
  if (xp.failed)
    return NULL;
  void *error = NULL;
  void *value = xp.invoke(method, self, args, &error);
  if (error) {
    REPORT("[stock] XP invocation failed\n");
    xp.failed = true;
  }
  return value;
}
static void *orb_native(uintptr_t handle) { return handle ? ref(target.read(handle), api.native) : NULL; }
static void orb_show(OrbSource *s) {
  void *renderer = orb_native(s->renderer);
  if (s->hidden && renderer)
    xp.enable(renderer, true);
  // An inactive pickup will play automatically when the pool reuses it.
  void *visual = orb_native(s->visual);
  if (s->stopped && visual && xp.active(visual)) {
    void *ps = ref(target.read(s->visual), xp.ps);
    if (ref(ps, api.native)) {
      bool children = false;
      void *error = NULL;
      xp.invoke(xp.play, ps, (void *[]){&children}, &error);
      if (error)
        REPORT("[stock] XP restore failed\n");
    }
  }
  s->hidden = false;
}
static void orb_remove(int i) {
  OrbSource *s = xp.sources + i;
  orb_show(s);
  if (s->visual)
    target.drop(s->visual);
  if (s->transform)
    target.drop(s->transform);
  if (s->renderer)
    target.drop(s->renderer);
  *s = xp.sources[--xp.count];
}
static uintptr_t orb_array(void *cls, int n) {
  void *a = xp.array(cls, n);
  return a ? target.hold(a, false) : 0;
}
static bool orb_setup(void) {
  void *mesh = xp.create(xp.mesh_class);
  if (!mesh || !(xp.mesh = target.hold(mesh, false)))
    return false;
  orb_call(xp.ctor, mesh, NULL);
  orb_call(xp.dynamic, mesh, NULL);
  xp.arrays[0] = orb_array(xp.v3, ORB_LIMIT * 4);
  xp.arrays[1] = orb_array(xp.v3, ORB_LIMIT * 4);
  xp.arrays[2] = orb_array(xp.v2, ORB_LIMIT * 4);
  xp.arrays[3] = orb_array(xp.color, ORB_LIMIT * 4);
  xp.arrays[4] = orb_array(xp.index, ORB_LIMIT * 6);
  for (int i = 0; i < 5; i++)
    if (!xp.arrays[i])
      return false;
  orb_indices((int *)((char *)target.read(xp.arrays[4]) + 32));
  return !xp.failed;
}
static uint32_t orb_tint(void *obj, int slot) {
  float rgba[4];
  memcpy(rgba, (char *)obj + xp.colors_at[slot], sizeof rgba);
  uint32_t tint = 0;
  for (int i = 0; i < 4; i++) {
    float s = fminf(1, fmaxf(0, rgba[i]));
    if (i != 3)
      s = s <= .04045f ? s / 12.92f : powf((s + .055f) / 1.055f, 2.4f);
    tint |= (uint32_t)(s * 255 + .5f) << (8 * i);
  }
  return tint;
}
static void orb_register(void *obj, int slot) {
  if (!running || !xp.ready || xp.failed)
    return;
  for (int i = 0; i < xp.count; i++)
    if (target.read(xp.sources[i].visual) == obj) {
      xp.sources[i].color = orb_tint(obj, slot);
      return;
    }
  if (xp.count >= ORB_LIMIT)
    return;
  void *ps = ref(obj, xp.ps);
  if (!ref(ps, api.native))
    return;
  void *type = xp.reflect(xp.type(xp.renderer_class));
  if (!type)
    return;
  void *renderer = orb_call(xp.component, ps, &type);
  void *tr = orb_call(xp.transform, obj, NULL);
  if (!ref(renderer, api.native) || !ref(tr, api.native) || !xp.enabled(ref(renderer, api.native)))
    return;
  void *mat = orb_call(xp.material, renderer, NULL);
  if (!ref(mat, api.native))
    return;
  if (!xp.mat)
    xp.mat = target.hold(mat, false);
  if (!xp.mat || orb_native(xp.mat) != ref(mat, api.native))
    return;
  OrbSource *s = &xp.sources[xp.count++];
  *s = (OrbSource){.visual = target.hold(obj, false),
                   .renderer = target.hold(renderer, false),
                   .transform = target.hold(tr, false),
                   .born = xp.time(),
                   .color = orb_tint(obj, slot)};
  if (!s->visual || !s->renderer || !s->transform)
    orb_remove(xp.count - 1);
  else
    xp.added++;
}
static void orb_value(void *obj, int value, const void *info) {
  xp.value(obj, value, info);
  int tier;
  memcpy(&tier, (char *)obj + xp.tier, 4);
  orb_register(obj, tier == 50 ? 2 : tier == 10 ? 1 : 0);
}
static void orb_echo(void *obj, const void *info) {
  xp.echo(obj, info);
  orb_register(obj, 3);
}
static void orb_draw(void *camera) {
  void *view = orb_call(xp.transform, camera, NULL);
  void *tr = ref(view, api.native);
  if (!tr || !orb_native(xp.mat))
    return;
  Vec eye;
  float q[4];
  xp.position(tr, &eye);
  xp.rotation(tr, q);
  float x = q[0], y = q[1], z = q[2], w = q[3];
  Vec right = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)};
  Vec up = {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)};
  Vec forward = {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
  float now = xp.time();
  static Orb orbs[ORB_LIMIT];
  for (int i = 0; i < xp.count;) {
    OrbSource *s = xp.sources + i;
    void *visual = orb_native(s->visual), *t = orb_native(s->transform);
    if (!visual || !t || !orb_native(s->renderer) || !xp.active(visual)) {
      orb_remove(i);
      continue;
    }
    Vec p, scale;
    xp.position(t, &p);
    xp.scale(t, &scale);
    float d = (p.x - eye.x) * forward.x + (p.y - eye.y) * forward.y + (p.z - eye.z) * forward.z;
    orbs[i++] = (Orb){p, scale.x * .5f, d, now - s->born, s->color};
  }
  if (!xp.count)
    return;
  bool first = !xp.mesh;
  if (first && !orb_setup()) {
    xp.failed = true;
    return;
  }
  if (!orb_native(xp.mesh)) {
    xp.failed = true;
    return;
  }
  void *data[5];
  for (int i = 0; i < 5; i++)
    data[i] = target.read(xp.arrays[i]);
  OrbStream out = {(void *)((char *)data[0] + 32), (void *)((char *)data[1] + 32),
                   (void *)((char *)data[2] + 32), (void *)((char *)data[3] + 32)};
  orb_write(out, orbs, xp.count, right, up, forward);
  void *mesh = target.read(xp.mesh);
  orb_call(xp.verts, mesh, &data[0]);
  orb_call(xp.normals, mesh, &data[1]);
  orb_call(xp.uv, mesh, &data[2]);
  orb_call(xp.colors, mesh, &data[3]);
  if (first)
    orb_call(xp.triangles, mesh, &data[4]);
  float identity[16] = {[0] = 1, [5] = 1, [10] = 1, [15] = 1};
  int layer = 10;
  orb_call(xp.draw, NULL, (void *[]){mesh, identity, target.read(xp.mat), &layer});
  if (xp.failed)
    return;
  for (int i = 0; i < xp.count; i++) {
    OrbSource *s = xp.sources + i;
    if (!s->hidden) {
      // Only after successfully submitting a replacement. Leave children alone.
      void *ps = ref(target.read(s->visual), xp.ps);
      if (ref(ps, api.native)) {
        bool children = false;
        int clear = 0;
        orb_call(xp.stop, ps, (void *[]){&children, &clear});
        if (xp.failed)
          return;
        s->stopped = true;
      }
      xp.enable(orb_native(s->renderer), false);
      s->hidden = true;
    }
  }
  xp.frames++;
  xp.drawn += xp.count;
}
static void orb_camera(void *self, const void *info) {
  xp.camera(self, info);
  if (!xp.count)
    return;
  void *camera = ref(self, xp.camera_field);
  unsigned before = xp.frames;
  if (running && !xp.failed && ref(camera, api.native))
    orb_draw(camera);
  if (before == xp.frames)
    while (xp.count)
      orb_remove(xp.count - 1);
}
static bool orb_init(void *game, const void **assemblies, size_t n, void *(*image)(const void *),
                     void *(*find)(void *, const char *, const char *),
                     void *(*method)(void *, const char *, int), void *(*resolve)(const char *)) {
  if (!target.hold || !target.read || !target.drop)
    return false;
  void *visual = find(game, "Inventory__Items__Pickups.Pickups", "XpVisuals");
  void *player = find(game, "", "PlayerCamera");
  if (!visual || !player || api.field(visual, "slot"))
    return false;
  xp.ps = member(visual, "ps");
  xp.tier = member(visual, "currentXpTier");
  xp.camera_field = member(player, "camera");
  if (!xp.ps || !xp.tier || !xp.camera_field)
    return false;
  const char *names[] = {"c_low", "c_mid", "c_high", "c_echo"};
  for (int i = 0; i < 4; i++)
    if (!(xp.colors_at[i] = member(visual, names[i])))
      return false;
  void *particles = NULL, *component = NULL, *renderer = NULL, *graphics = NULL;
  for (size_t i = 0; i < n; i++) {
    void *im = image(assemblies[i]);
    if (!xp.index)
      xp.index = find(im, "System", "Int32");
    if (!particles)
      particles = find(im, "UnityEngine", "ParticleSystem");
    if (!xp.renderer_class)
      xp.renderer_class = find(im, "UnityEngine", "ParticleSystemRenderer");
    if (!xp.mesh_class && (xp.mesh_class = find(im, "UnityEngine", "Mesh"))) {
      xp.v3 = find(im, "UnityEngine", "Vector3");
      xp.v2 = find(im, "UnityEngine", "Vector2");
      xp.color = find(im, "UnityEngine", "Color32");
      component = find(im, "UnityEngine", "Component");
      renderer = find(im, "UnityEngine", "Renderer");
      graphics = find(im, "UnityEngine", "Graphics");
    }
  }
  if (!particles || !xp.v3 || !xp.v2 || !xp.color || !xp.index || !xp.renderer_class || !component ||
      !renderer || !graphics)
    return false;
#define NEED(key, expr)                                                                                      \
  if (!(xp.key = (void *)(expr))) {                                                                          \
    REPORT("[stock] XP missing " #key "\n");                                                                 \
    return false;                                                                                            \
  }
  NEED(stop, method(particles, "Stop", 2))
  NEED(play, method(particles, "Play", 1))
  NEED(array, so_sym(g_il2cpp, "il2cpp_array_new"))
  NEED(invoke, so_sym(g_il2cpp, "il2cpp_runtime_invoke"))
  NEED(create, so_sym(g_il2cpp, "il2cpp_object_new"))
  NEED(type, so_sym(g_il2cpp, "il2cpp_class_get_type"))
  NEED(reflect, so_sym(g_il2cpp, "il2cpp_type_get_object"))
  NEED(component, method(component, "GetComponent", 1))
  NEED(transform, method(component, "get_transform", 0))
  NEED(material, method(renderer, "get_sharedMaterial", 0))
  NEED(ctor, method(xp.mesh_class, ".ctor", 0))
  NEED(dynamic, method(xp.mesh_class, "MarkDynamic", 0))
  NEED(verts, method(xp.mesh_class, "set_vertices", 1))
  NEED(normals, method(xp.mesh_class, "set_normals", 1))
  NEED(uv, method(xp.mesh_class, "set_uv", 1))
  NEED(colors, method(xp.mesh_class, "set_colors32", 1))
  NEED(triangles, method(xp.mesh_class, "set_triangles", 1))
  NEED(draw, method(graphics, "DrawMesh", 4))
  NEED(time, resolve("UnityEngine.Time::get_time"))
  NEED(position, resolve("UnityEngine.Transform::get_position_Injected"))
  NEED(rotation, resolve("UnityEngine.Transform::get_rotation_Injected"))
  NEED(scale, resolve("UnityEngine.Transform::get_localScale_Injected"))
  NEED(active, resolve("UnityEngine.Behaviour::get_isActiveAndEnabled_Injected"))
  NEED(enabled, resolve("UnityEngine.Renderer::get_enabled_Injected"))
  NEED(enable, resolve("UnityEngine.Renderer::set_enabled_Injected"))
  NEED(camera, hook_arm64_replace(stock_code(method(player, "Update", 0)), (uintptr_t)orb_camera))
  NEED(value, hook_arm64_replace(stock_code(method(visual, "OnValueUpdated", 1)), (uintptr_t)orb_value))
  NEED(echo, hook_arm64_replace(stock_code(method(visual, "SetEchoXp", 0)), (uintptr_t)orb_echo))
#undef NEED
  xp.ready = true;
  return true;
}
static void stock_report(void) {
  REPORT("[stock] searches=%u fallback=%u candidates=%u added=%u live=%d batches=%u orbs=%u failed=%d "
         "reused=%u\n",
         target.hits, target.misses, target.matches, xp.added, xp.count, xp.frames, xp.drawn, xp.failed,
         target.reused);
  target.reused = target.hits = target.misses = target.matches = xp.added = xp.frames = xp.drawn = 0;
}
static void stock_leave(void) {
  target.cached = false;
  if (target.handle) {
    target.drop(target.handle);
    target.handle = 0;
  }
  while (xp.count)
    orb_remove(xp.count - 1);
  if (xp.mat) {
    target.drop(xp.mat);
    xp.mat = 0;
  }
}
