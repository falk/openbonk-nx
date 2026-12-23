// Test only: makes every run play the same fight. Two builds can then be
// compared window by window, which random maps and rolls never allowed.
//  - the map and all rolls get a fixed seed, again when gameplay starts;
//  - each frame moves game time by exactly 1/60 s, however long it took;
//  - the input script counts those frames once gameplay starts, and stands
//    still in menus, which last a different time in each run;
//  - with an ob-path.txt next to the loader (the [path] lines of an earlier
//    run), the player is put back on that route ten times a second. Shoves
//    from enemies otherwise lead every run somewhere else.
#include <string.h>
enum { REPLAY_SEED = 20231, REPLAY_START_S = 85, REPLAY_TICKS = 19200000 / 60 };
static u64 replay_t0;
static unsigned replay_frames; // since gameplay started; 0 before
_Atomic unsigned ob_play_frames; // the same without menus
static bool steering, replay_playing;
static float steer_x, steer_y, walk_x, walk_z;
static bool steer_hop;
static void (*replay_seed_unity)(int);
static void *(*replay_time)(void);
static void *replay_random, *replay_map_seed, *replay_ctor, *replay_class;
static void *(*replay_new)(void *);
static void (*replay_created)(void *, const void *);

// The clock of test_script.c and of the stages below.
u64 ob_script_tick(void) {
  if (!replay_t0)
    replay_t0 = armGetSystemTick();
  return replay_frames ? replay_t0 + REPLAY_START_S * 19200000ull + (u64)(ob_play_frames - 1) * REPLAY_TICKS
                       : armGetSystemTick();
}

// Replaces the scripted left stick with a walk between waypoints, and taps A
// to leave a menu.
void ob_script_pad(u64 *held, int *lx, int *ly) {
  if (replay_frames && !replay_playing) {
    *held = replay_frames % 60 < 8 ? HidNpadButton_A : 0;
    *lx = *ly = 0;
    return;
  }
  if (steering && ob_play_frames > 600) {
    *lx = (int)(steer_x * 32767);
    *ly = (int)(steer_y * 32767);
  }
}

static void replay_seed(const char *when) {
  int seed = REPLAY_SEED;
  replay_seed_unity(seed);
  void *err = NULL, *rnd = replay_new(replay_class), *args[] = {&seed};
  if (rnd)
    invoke(replay_ctor, rnd, args, &err);
  if (rnd && !err)
    sset(replay_random, rnd);
  // TimeManager's capture step: a count of ticks, ticks a second, divisor.
  // Its script setter was stripped from the engine; the field still works.
  struct {
    int64_t count;
    uint32_t rate, div;
  } step = {141120000 / 60, 141120000, 1};
  char *tm = replay_time();
  if (tm)
    memcpy(tm + 368, &step, sizeof step);
  printf("[replay] %s seeded=%d step=%d\n", when, rnd && !err, tm != NULL);
}

static void replay_on_created(void *self, const void *info) {
  replay_created(self, info);
  int seed = REPLAY_SEED;
  sset(replay_map_seed, &seed);
  replay_seed("map");
}

typedef struct {
  float x, y, z, vx, vy, vz;
} PathPoint;
enum { PATH_STEP = 6, PATH_MAX = 4096 };
static PathPoint path_points[PATH_MAX];
static int path_count;
static void path_load(void) {
  extern const char *path_base(void);
  char name[600], line[200];
  snprintf(name, sizeof name, "%s/ob-path.txt", path_base());
  FILE *f = fopen(name, "r");
  while (f && fgets(line, sizeof line, f)) {
    int i;
    PathPoint p;
    if (sscanf(line, "[path] %d %f %f %f %f %f %f", &i, &p.x, &p.y, &p.z, &p.vx, &p.vy, &p.vz) == 7 &&
        i == path_count && i < PATH_MAX)
      path_points[path_count++] = p;
  }
  if (f)
    fclose(f);
  printf("[replay] route points=%d\n", path_count);
}
// A fixed list of stick moves walked off the map's edge and fell for minutes.
// Circle a point well inside the map instead, whichever way the camera faces.
static void replay_steer(const float *at, float yaw) {
  static float cx, cz, last_x, last_z;
  static int stuck;
  unsigned f = ob_play_frames;
  if (!steering) {
    float far = __builtin_sqrtf(at[0] * at[0] + at[2] * at[2]), k = far > 120 ? 1 - 120 / far : 0;
    cx = at[0] * k;
    cz = at[2] * k;
    steering = true;
    printf("[replay] spawn %.0f %.0f, walking around %.0f %.0f\n", at[0], at[2], cx, cz);
  }
  int k = f / 360;
  float a = k * 2.4f, r = 25 + k * 17 % 35;
  float dx = cx + r * __builtin_cosf(a) - at[0], dz = cz + r * __builtin_sinf(a) - at[2];
  if (f % 60 == 0) {
    float mx = at[0] - last_x, mz = at[2] - last_z;
    stuck = mx * mx + mz * mz < 2 ? stuck + 1 : 0;
    last_x = at[0];
    last_z = at[2];
  }
  float away = __builtin_sqrtf(dx * dx + dz * dz) + 0.01f;
  walk_x = dx / away;
  walk_z = dz / away;
  steer_hop = stuck >= 3 && f % 60 == 0;
  float turn = stuck ? 1.2f * (stuck % 5) : 0; // around whatever is in the way
  float d = __builtin_atan2f(dx, dz) + turn - yaw * 0.017453293f;
  steer_x = __builtin_sinf(d);
  steer_y = __builtin_cosf(d);
}
static void replay_path(void *p) {
  static int state;
  static void *movement, *body, *cached, *input, *angles, *wanted;
  static void (*get_pos)(void *, float *), (*get_vel)(void *, float *), (*set_pos)(void *, const float *),
      (*set_vel)(void *, const float *);
  static float drift;
  if (state < 0)
    return;
  int i = (ob_play_frames - 1) / PATH_STEP;
  void *move = NULL, *rb = NULL, *native = NULL;
  if (!state) {
    state = -1;
    void *(*klass)(void *) = (void *)so_sym(g_il2cpp, "il2cpp_object_get_class");
    void *(*resolve)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
    get_pos = resolve("UnityEngine.Rigidbody::get_position_Injected");
    get_vel = resolve("UnityEngine.Rigidbody::get_velocity_Injected");
    set_pos = resolve("UnityEngine.Rigidbody::set_position_Injected");
    set_vel = resolve("UnityEngine.Rigidbody::set_velocity_Injected");
    if ((movement = field(klass(p), "playerMovement")))
      get(p, movement, &move);
    if (move && (body = field(klass(move), "rb")))
      get(move, body, &rb);
    if (rb)
      cached = field(klass(rb), "m_CachedPtr");
    void *keys = NULL;
    if ((input = field(klass(p), "playerInput")))
      get(p, input, &keys);
    if (keys) {
      angles = field(klass(keys), "cameraRotation");
      wanted = field(klass(keys), "desiredCameraRotation");
    }
    if (!angles || !wanted || !cached || !get_pos || !get_vel || !set_pos || !set_vel) {
      puts("[replay] route unavailable");
      return;
    }
    state = 1;
  }
  get(p, movement, &move);
  if (move)
    get(move, body, &rb);
  if (rb)
    get(rb, cached, &native);
  if (!native)
    return;
  float at[3], v[3];
  get_pos(native, at);
  void *keys = NULL;
  get(p, input, &keys);
  if (keys) {
    // Look around by frame number. Stick moves add up timing differences, and
    // each game build then ended up drawing a different view.
    float f = ob_play_frames, turn[3] = {10 + 14 * __builtin_sinf(f * 0.0071f),
                                         f * 0.12f + 110 * __builtin_sinf(f * 0.0047f) + 45 * __builtin_sinf(f * 0.0193f), 0};
    set(keys, angles, turn);
    set(keys, wanted, turn);
    replay_steer(at, turn[1]);
  }
  if (!path_count && ob_play_frames > 600) {
    // While recording: no launches across the map, and out of any pit.
    get_vel(native, v);
    float flat = __builtin_sqrtf(v[0] * v[0] + v[2] * v[2]), k = flat > 14 ? 14 / flat : 1;
    bool fast = flat > 14 || v[1] > 16;
    v[0] *= k;
    v[2] *= k;
    if (v[1] > 16)
      v[1] = 16;
    if (steer_hop) {
      v[0] = 12 * walk_x;
      v[1] = 16;
      v[2] = 12 * walk_z;
    }
    if (fast || steer_hop)
      set_vel(native, v);
  }
  if ((ob_play_frames - 1) % PATH_STEP)
    return;
  get_vel(native, v);
  if (i < path_count) {
    const PathPoint *t = &path_points[i];
    float dx = at[0] - t->x, dy = at[1] - t->y, dz = at[2] - t->z, d = dx * dx + dy * dy + dz * dz;
    if (d > drift)
      drift = d;
    set_pos(native, &t->x);
    set_vel(native, &t->vx);
    if (i % 100 == 0) {
      printf("[replay] point %d largest correction %.2f m\n", i, __builtin_sqrtf(drift));
      drift = 0;
    }
  } else if (!path_count)
    printf("[path] %d %.3f %.3f %.3f %.3f %.3f %.3f\n", i, at[0], at[1], at[2], v[0], v[1], v[2]);
}

#ifdef EFFECT_COUNTS
// Every ten seconds: the live particle systems by name.
static void replay_effects(void) {
  static void *type;
  static void *(*all)(void *, bool);
  static void *name_of;
  if (!type) {
    void *(*domain)(void) = (void *)so_sym(g_il2cpp, "il2cpp_domain_get");
    const void **(*assemblies)(void *, size_t *) = (void *)so_sym(g_il2cpp, "il2cpp_domain_get_assemblies");
    void *(*image)(const void *) = (void *)so_sym(g_il2cpp, "il2cpp_assembly_get_image");
    void *(*class_type)(void *) = (void *)so_sym(g_il2cpp, "il2cpp_class_get_type");
    void *(*type_object)(void *) = (void *)so_sym(g_il2cpp, "il2cpp_type_get_object");
    void *(*resolve)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
    all = resolve("UnityEngine.Object::FindObjectsOfType");
    size_t n = 0;
    const void **a = assemblies(domain(), &n);
    for (size_t i = 0; i < n; ++i) {
      void *im = image(a[i]), *o = find(im, "UnityEngine", "Object"), *c = find(im, "UnityEngine", "ParticleSystem");
      if (o)
        name_of = method(o, "get_name", 0);
      if (c)
        type = type_object(class_type(c));
    }
    printf("[effects] type=%d all=%d name=%d\n", !!type, !!all, !!name_of);
  }
  if (!type || !all || !name_of)
    return;
  struct {
    char name[40];
    int count;
  } kinds[80];
  int used = 0;
  char *list = all(type, false);
  int total = list ? *(int *)(list + 24) : 0;
  for (int i = 0; i < total; i++) {
    void *err = NULL;
    char *text = invoke(name_of, ((void **)(list + 32))[i], NULL, &err), name[40] = "?";
    if (text) {
      int len = *(int *)(text + 16), k = 0;
      for (; k < len && k < 39; k++)
        name[k] = ((uint16_t *)(text + 20))[k];
      name[k] = 0;
    }
    int k = 0;
    while (k < used && strcmp(kinds[k].name, name))
      k++;
    if (k == 80)
      continue;
    if (k == used)
      strcpy(kinds[used].name, name), kinds[used++].count = 0;
    kinds[k].count++;
  }
  printf("[effects] window=%u total=%d", ob_play_frames / 120, total);
  for (int i = 0; i < used; i++)
    printf(" %s=%d", kinds[i].name, kinds[i].count);
  puts("");
}
#endif

static void replay_update(int playing) {
  static int state, wait;
  if (state < 0)
    return;
  if (!state) {
    if (++wait < 60)
      return;
    state = -1;
    void *(*domain)(void) = (void *)so_sym(g_il2cpp, "il2cpp_domain_get");
    const void **(*assemblies)(void *, size_t *) = (void *)so_sym(g_il2cpp, "il2cpp_domain_get_assemblies");
    void *(*image)(const void *) = (void *)so_sym(g_il2cpp, "il2cpp_assembly_get_image");
    void *(*resolve)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
    void (*ready)(void *) = (void *)so_sym(g_il2cpp, "il2cpp_runtime_class_init");
    replay_new = (void *)so_sym(g_il2cpp, "il2cpp_object_new");
    find = (void *)so_sym(g_il2cpp, "il2cpp_class_from_name");
    field = (void *)so_sym(g_il2cpp, "il2cpp_class_get_field_from_name");
    method = (void *)so_sym(g_il2cpp, "il2cpp_class_get_method_from_name");
    invoke = (void *)so_sym(g_il2cpp, "il2cpp_runtime_invoke");
    sset = (void *)so_sym(g_il2cpp, "il2cpp_field_static_set_value");
    void *gm = NULL, *map = NULL, *mine = NULL;
    size_t n = 0;
    const void **a = assemblies(domain(), &n);
    for (size_t i = 0; i < n; ++i) {
      void *im = image(a[i]), *c;
      if ((c = find(im, "", "GameManager"))) gm = c;
      if ((c = find(im, "", "MapGenerationController"))) map = c;
      if ((c = find(im, "Utility", "MyRandom"))) mine = c;
      if ((c = find(im, "System", "Random"))) replay_class = c;
    }
    replay_seed_unity = resolve("UnityEngine.Random::InitState");
    const uint32_t *dt = resolve("UnityEngine.Time::get_deltaTime"), *scale = resolve("UnityEngine.Time::get_timeScale");
    // get_deltaTime: str x30; bl GetTimeManager; ldr w9, [x0, #296].
    // get_timeScale: str x30; bl GetTimeManager; ldr s0, [x0, #428].
    if (dt && scale && dt[1] >> 26 == 0x25 && dt[2] == 0xb9412809 && scale[2] == 0xbd41ac00)
      replay_time = (void *)(dt + 1 + ((int32_t)(dt[1] << 6) >> 6));
    void *create = gm ? method(gm, "CreateInstances", 0) : NULL;
    if (map && mine && replay_class) {
      ready(mine);
      ready(map);
      replay_random = field(mine, "random");
      replay_map_seed = field(map, "mapSeed");
      replay_ctor = method(replay_class, ".ctor", 1);
    }
    uintptr_t pc = 0;
    if (create)
      memcpy(&pc, create, sizeof pc);
    if (replay_seed_unity && replay_time && replay_random && replay_map_seed && replay_ctor &&
        pc - g_il2cpp->base < g_il2cpp->text_size)
      replay_created = (void *)hook_arm64_replace(pc, (uintptr_t)replay_on_created);
    printf("[replay] installed=%d seed=%d time=%d create=%d random=%d map=%d ctor=%d\n", !!replay_created,
           !!replay_seed_unity, !!replay_time, !!create, !!replay_random, !!replay_map_seed, !!replay_ctor);
    if (!replay_created)
      return;
    path_load();
    appletSetAutoSleepDisabled(true); // scripted input does not keep it awake
    state = 1;
  }
  replay_playing = playing;
  if (playing)
    ++ob_play_frames;
  if (replay_frames)
    ++replay_frames;
  else if (playing) {
    replay_frames = 1;
    replay_seed("play");
  }
}
