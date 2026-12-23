// Profile-only. Sample the last fixed-update buffer, including partial meshes
// Unity considers visible. Overlap and terrain can still obscure their pixels.
#include <string.h>
static void sample_visibility(void *em, int live, int level, u64 now) {
  static u64 last;
  if (last && armTicksToNs(now - last) < 250000000)
    return;
  last = now;
  static bool tried;
  static void *buffer, *items, *size, *renderer, *native;
  static void *(*klass)(void *);
  static bool (*visible)(void *);
  if (!tried) {
    tried = true;
    klass = (void *)so_sym(g_il2cpp, "il2cpp_object_get_class");
    void *(*resolve)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
    if (resolve)
      visible = resolve("UnityEngine.Renderer::get_isVisible_Injected");
    if (klass)
      buffer = field(klass(em), "enemyUpdateBuffer");
    if (!buffer || !visible)
      puts("[screen] unavailable");
  }
  if (!buffer || !visible)
    return;
  void *list = NULL, *array = NULL;
  int n = 0;
  get(em, buffer, &list);
  if (!list)
    return;
  if (!items || !size) {
    items = field(klass(list), "_items");
    size = field(klass(list), "_size");
  }
  if (!items || !size)
    return;
  get(list, items, &array);
  get(list, size, &n);
  if (!array || n < 0 || n > 4096)
    return;
  uintptr_t capacity;
  memcpy(&capacity, (char *)array + 24, 8);
  if (capacity < (uintptr_t)n)
    return;
  int shown = 0, sampled = 0;
  for (int i = 0; i < n; ++i) {
    void *enemy = NULL, *mesh = NULL, *ptr = NULL;
    memcpy(&enemy, (char *)array + 32 + 8 * i, 8);
    if (!enemy)
      continue;
    if (!renderer)
      renderer = field(klass(enemy), "renderer");
    if (!renderer)
      return;
    get(enemy, renderer, &mesh);
    if (!mesh)
      continue;
    if (!native)
      native = field(klass(mesh), "m_CachedPtr");
    if (!native)
      return;
    get(mesh, native, &ptr);
    if (ptr) {
      sampled++;
      shown += visible(ptr);
    }
  }
  printf("[screen] level=%d live=%d buffer=%d sampled=%d visible=%d\n", level, live, n, sampled, shown);
}
