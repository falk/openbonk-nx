// Exercise camera ownership and fog transitions without a running Unity player.
#include "visibility.c"
#include <assert.h>
#include <string.h>

Config config = {.fog_cull = 1};
static so_module fake;
so_module *g_il2cpp = &fake;
static float first = 800, second = 200, *active = &first, *root;
static float amount = .007f, linear = 125;
static int type = 3, depth[2] = {1, 1};
static uint8_t on = 1;
void log_printf(const char *fmt, ...) { (void)fmt; }
static void *identity(void *x) { return x; }
static void *domain_mock(void) { return &fake; }
static const void **list(void *domain_arg, size_t *n) {
  static const void *item;
  item = domain_arg;
  *n = 1;
  return &item;
}
static void *module_mock(const void *p) { return (void *)p; }
static void *lookup(void *p, const char *ns, const char *name) {
  (void)ns;
  (void)name;
  return p;
}
static const void *property(void *p, const char *name, int argc) {
  (void)p;
  (void)argc;
  return name;
}
static float layers[2][32];
static void layer_get(void *obj, LayerSpan *span) {
  assert(span->length == 32);
  memcpy(span->data, layers[obj == &second], sizeof(layers[0]));
}
static void layer_set(void *obj, LayerSpan *span) {
  assert(span->length == 32);
  memcpy(layers[obj == &second], span->data, sizeof(layers[0]));
}
static void *camera_icall(const char *name) {
  if (!strcmp(name, "UnityEngine.Camera::GetLayerCullDistances_Injected"))
    return layer_get;
  if (!strcmp(name, "UnityEngine.Camera::SetLayerCullDistances_Injected"))
    return layer_set;
  return NULL;
}
static void *field_lookup(void *cls, const char *name) {
  assert(!strcmp(name, "m_CachedPtr"));
  return cls;
}
static void field_value(void *obj, void *field, void *value) {
  assert(field == &fake);
  *(void **)value = obj;
}
static uintptr_t keep(void *obj, bool pinned) {
  assert(!root && !pinned);
  root = obj;
  return (uintptr_t)obj;
}
static void *fetch(uintptr_t h) {
  assert(h == (uintptr_t)root);
  return root;
}
static void drop(uintptr_t h) {
  assert(h == (uintptr_t)root && root);
  root = NULL;
}
static void *call(const void *m, void *obj, void **args, void **err) {
  (void)err;
  if (m == camera)
    return active;
  if (m == get_far)
    return obj;
  if (m == set_far) {
    *(float *)obj = *(float *)args[0];
    return NULL;
  }
  if (m == get_depth)
    return &depth[obj == &second];
  if (m == set_depth) {
    depth[obj == &second] = *(int *)args[0];
    return NULL;
  }
  if (m == mode)
    return &type;
  if (m == density)
    return &amount;
  if (m == end)
    return &linear;
  assert(m == fog);
  return &on;
}
uintptr_t so_sym(so_module *mod, const char *s) {
  assert(mod == &fake);
#define API(name, impl)                                                                                      \
  if (!strcmp("il2cpp_" #name, s))                                                                           \
  return (uintptr_t)impl
  API(resolve_icall, camera_icall);
  API(class_get_field_from_name, field_lookup);
  API(field_get_value, field_value);
  API(domain_get, domain_mock);
  API(thread_current, domain_mock);
  API(domain_get_assemblies, list);
  API(assembly_get_image, module_mock);
  API(class_from_name, lookup);
  API(class_get_method_from_name, property);
  API(object_unbox, identity);
  API(runtime_invoke, call);
  API(gchandle_new, keep);
  API(gchandle_get_target, fetch);
  API(gchandle_free, drop);
  return 0;
}
static void tick(void) {
  for (int i = 0; i < 30; i++)
    ob_visibility(1);
}
int main(void) {
  tick();
  assert(first == 308);
  active = &second;
  tick();
  assert(first == 800 && second == 200 && !root);
  amount = .035f;
  tick();
  assert(second == 100);
  amount = .007f;
  tick();
  assert(second == 200 && !root);
  type = 1;
  tick();
  assert(second == linear);
  second = 150; // Stage code replaced the far plane.
  tick();
  assert(second == linear);
  on = 0;
  tick();
  assert(second == 150 && !root);
  on = 1;
  tick();
  ob_visibility(0);
  assert(second == 150 && !root);
  tick();
  config.fog_cull = 0;
  ob_visibility(1);
  assert(second == 150 && !root);
  config.skip_depth_texture = 1;
  tick();
  assert(depth[1] == 0 && second == 150 && root == active);
  config.fog_cull = 1;
  tick();
  assert(depth[1] == 0 && second == linear);
  active = &first;
  tick();
  assert(depth[1] == 1 && second == 150 && depth[0] == 0 && first == linear);
  config.skip_depth_texture = 0;
  ob_visibility(1);
  assert(depth[0] == 1 && first == linear);
  config.skip_depth_texture = 1;
  tick();
  depth[0] = 3; // Combined depth and normals requested by the engine.
  tick();
  assert(depth[0] == 3);
  ob_visibility(0);
  assert(!root && depth[0] == 3 && first == 800);
  depth[0] = 1;
  tick();
  ob_visibility(0);
  assert(!root && depth[0] == 1 && first == 800);
  tick();
  assert(depth[0] == 0);
  depth[0] = 1; // An active effect requested the texture again.
  tick();
  tick();
  assert(depth[0] == 1 && depth_required);
  ob_visibility(0);
  assert(!root && !depth_required && depth[0] == 1);
  config.skip_depth_texture = config.fog_cull = 0;
  layers[0][12] = 270;
  layers[1][12] = 95;
  layers[0][6] = 350;
  config.object_distance = 140;
  tick();
  assert(layers[0][12] == 140 && layers[0][6] == 350 && first == 800);
  layers[0][6] = 400;
  config.object_distance = 100;
  ob_visibility(1);
  assert(layers[0][12] == 100 && layers[0][6] == 400);
  active = &second;
  tick();
  assert(layers[0][12] == 270 && layers[1][12] == 95 && !root);
  layers[1][12] = 0;
  tick();
  assert(layers[1][12] == 100);
  layers[1][12] = 90;
  ob_visibility(0);
  assert(layers[1][12] == 90 && !root);
  layers[1][12] = 0;
  tick();
  config.object_distance = 0;
  ob_visibility(1);
  assert(layers[1][12] == 0 && !root);
  puts("Camera switches, depth modes, fog and object layer restoration passed");
}
