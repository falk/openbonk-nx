// Single-run diagnostic for a disposable Profile save. The fixed-step control
// deliberately trades simulation progress for fewer ticks per player loop.
#ifdef SD_LOG
#include "so_util.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <switch.h>
extern so_module *g_il2cpp;
_Atomic int ob_count = -1, ob_final = 0;
static void *(*find)(void *, const char *, const char *);
static void *(*field)(void *, const char *);
static void (*get)(void *, void *, void *);
static void (*set)(void *, void *, void *);
static void (*sget)(void *, void *);
static void (*sset)(void *, void *);
static void *(*method)(void *, const char *, int);
static void *(*invoke)(void *, void *, void **, void **);
static void *(*unbox)(void *);
static void *manager, *num, *summoner, *final, *player, *inventory, *health,
    *hp, *timer, *swarm, *duration;
static void *tick, *game_manager, *game_timer;
static float (*fixed_step)(void), (*max_step)(void);
static void (*limit)(float);
#if defined(EQUIPPED_SWARM) || defined(CROWD_STRESS)
static void disable_xp(void *game_image) {
  // Avoid level-up menus during the burst. Only this test process is affected.
  void *xp =
      find(game_image, "Inventory__Items__Pickups.Xp_and_Levels", "PlayerXp");
  void *cap = xp ? field(xp, "maxXpMultiplier") : NULL;
  if (cap) {
    float zero = 0, actual = -1;
    sset(cap, &zero);
    sget(cap, &actual);
    printf("[kit] xp cap=%.2f\n", actual);
  } else
    puts("[kit] missing XP cap");
}
#endif
#ifdef EQUIPPED_SWARM
#include "swarm_loadout.h"
#ifdef SCREEN_COUNTS
#include "swarm_visibility.h"
#include "swarm_replay.h"
#endif
#endif
static bool init(void) {
  void *(*domain)(void);
  const void **(*assemblies)(void *, size_t *);
  void *(*image)(const void *);
#define LOAD(dst, name)                                                        \
  if (!(dst = (void *)so_sym(g_il2cpp, "il2cpp_" #name))) {                    \
    puts("[swarm] missing " #name);                                            \
    return false;                                                              \
  }
  LOAD(domain, domain_get);
  LOAD(assemblies, domain_get_assemblies);
  LOAD(image, assembly_get_image);
  LOAD(find, class_from_name);
  LOAD(field, class_get_field_from_name);
  LOAD(get, field_get_value);
  LOAD(set, field_set_value);
  LOAD(sget, field_static_get_value);
  LOAD(sset, field_static_set_value);
  LOAD(method, class_get_method_from_name);
  LOAD(invoke, runtime_invoke);
  LOAD(unbox, object_unbox);
  void *(*resolve)(const char *);
  LOAD(resolve, resolve_icall);
  fixed_step = resolve("UnityEngine.Time::get_fixedDeltaTime");
  max_step = resolve("UnityEngine.Time::get_maximumDeltaTime");
  limit = resolve("UnityEngine.Time::set_maximumDeltaTime");
  size_t n = 0;
  const void **a = assemblies(domain(), &n);
  for (size_t i = 0; i < n; ++i) {
    void *im = image(a[i]),
         *m = find(im, "Assets.Scripts.Managers", "EnemyManager");
    if (!m)
      continue;
    void *my = find(im, "Assets.Scripts.Actors.Player", "MyPlayer"),
         *inv = find(im, "", "PlayerInventory");
    void *ph = find(im, "Assets.Scripts.Inventory__Items__Pickups",
                    "PlayerHealth"),
         *t = find(im, "Assets.Scripts.Utility", "MyTime");
    void *sc =
        find(im, "Assets.Scripts.Game.Spawning.New", "SummonerController");
    if (!my || !inv || !ph || !t || !sc) {
      printf("[swarm] classes missing my=%d inv=%d ph=%d t=%d sc=%d\n", !!my,
             !!inv, !!ph, !!t, !!sc);
      return false;
    }
#define FIELD(v, c, k)                                                         \
  if (!(v = field(c, #k))) {                                                   \
    puts("[swarm] missing " #k);                                               \
    return false;                                                              \
  }
#ifdef EQUIPPED_SWARM
    game_image = im;
    inv_class = inv;
#ifdef SCREEN_COUNTS
    disable_xp(im);
#endif
#elif defined(CROWD_STRESS)
    disable_xp(im);
#endif
    void *gm = find(im, "", "GameManager");
    if (!gm) return false;
    FIELD(game_manager, gm, Instance);
    FIELD(game_timer, gm, gameTimer);
    FIELD(manager, m, Instance);
    FIELD(num, m, numEnemies);
    FIELD(summoner, m, summonerController);
    FIELD(final, sc, isFinalSwarmStarted);
    FIELD(player, my, Instance);
    FIELD(inventory, my, inventory);
    FIELD(health, inv, playerHealth);
    FIELD(hp, ph, hp);
    FIELD(timer, t, stageTimer);
    FIELD(tick, t, tick);
    FIELD(swarm, t, finalSwarmTimer);
    duration = method(sc, "GetStageTimeMax", 0);
    return duration != NULL;
  }
  return false;
}
void stress_update(int playing) {
  static int state, frames;
  static u64 last;
  static float first, original, step;
  static int mode;
#ifdef SCREEN_COUNTS
  replay_update(playing);
#endif
  if (!playing && mode == 1) {
    limit(original);
    mode = 2;
    puts("[step] exited control on gameplay interruption");
  }
  if (!playing || state < 0)
    return;
  if (!state) {
    if (!init()) {
      puts("[swarm] unavailable");
      state = -1;
      return;
    }
    puts("[swarm] ready");
    state = 1;
  }
  void *em = NULL, *sc = NULL, *p = NULL, *inv = NULL, *ph = NULL;
  sget(manager, &em);
  sget(player, &p);
  if (!em || !p)
    return;
#ifdef SCREEN_COUNTS
  if (replay_frames)
    replay_path(p);
#ifdef EFFECT_COUNTS
  if (ob_play_frames % 600 == 60)
    replay_effects();
#endif
#endif
  get(em, summoner, &sc);
  get(p, inventory, &inv);
  if (!sc || !inv)
    return;
  get(inv, health, &ph);
  if (!ph)
    return;
  int h = 0, count = 0;
  unsigned char active = 0;
  get(ph, hp, &h);
  get(em, num, &count);
  get(sc, final, &active);
  if (h > 0 && h < 5000) {
    h = 10000;
    set(ph, hp, &h);
  }
  ob_count = count;
  ob_final = active;
  float elapsed = 0, scene = 0;
  sget(swarm, &elapsed);
  sget(timer, &scene);
  if (++frames > 240 && state == 1) {
    void *err = NULL, *v = invoke(duration, sc, NULL, &err);
    if (!v || err) {
      state = -1;
      return;
    }
    float end = *(float *)unbox(v);
    if (!(end >= 1 && end < 5000)) {
      printf("[swarm] invalid duration %.2f\n", end);
      state = -1;
      return;
    }
    printf("[swarm] advancing to %.1f\n", end);
    // PickupManager uses GameManager.GetAliveTime for its stacking radius.
    void *game = NULL;
    sget(game_manager, &game);
    if (!game)
      return;
    set(game, game_timer, &end);
    sset(timer, &end);
    state = 2;
  } else if (state == 2 && active && elapsed > 2.0f) {
    void *game = NULL;
    sget(game_manager, &game);
    if (!game)
      return;
    float alive = 0;
    get(game, game_timer, &alive);
    alive += 93.0f - elapsed;
    set(game, game_timer, &alive);
    get(game, game_timer, &alive);
    printf("[swarm] alive=%.2f\n", alive);
    elapsed = 93.0f;
    sset(swarm, &elapsed);
    state = 3;
  }
#ifdef SCREEN_COUNTS
  u64 now = ob_script_tick();
#else
  u64 now = armGetSystemTick();
#endif
#ifdef SCREEN_COUNTS
  static int level;
  static u64 grant;
  sample_visibility(em, count, level, now);
#endif

  static int prev, updates, ticks, peak;
  static u64 full;
  int current = 0;
  sget(tick, &current);
  if (!last) {
    last = now;
    prev = current;
    first = scene;
    if (fixed_step && max_step && limit) {
      original = max_step();
      step = fixed_step();
      printf("[step] fixed=%.6f maximum=%.6f\n", step, original);
    }
    return;
  }
  int delta = current - prev;
  prev = current;
  ticks += delta;
  if (delta > peak)
    peak = delta;
  ++updates;
  double seconds = armTicksToNs(now - last) * 1e-9;
  if (seconds >= 1) {
    printf("[step] mode=%d enemies=%d wall=%.4f game=%.4f updates=%d ticks=%d "
           "peak=%d hp=%d\n",
           mode, count, seconds, scene - first, updates, ticks, peak, h);
    last = now;
    first = scene;
    updates = ticks = peak = 0;
    if (active && count >= 295 && !full)
      full = now;
#ifdef EQUIPPED_SWARM
    static u64 report;
    if(full && !mode){
      mode=3;
#ifdef SCREEN_COUNTS
      level = equip(inv, 10, 1) ? 10 : -1;
      grant = now;
      printf("[kit] complete=%d\n", level == 10);
#else
      printf("[kit] complete=%d\n", equip(inv, 0, 4));
#endif
      report=now;
    }
#ifdef SCREEN_COUNTS
    if (level == 10 && armTicksToNs(now - grant) >= 45000000000ull) {
      level = equip(inv, 0, 3) ? 40 : -1;
      printf("[kit] maxed=%d\n", level == 40);
    }
#endif
    if(report && armTicksToNs(now-report)>5000000000ull){
      damage_report();
      report=now;
    }
#elif !defined(CROWD_STRESS)
    if (full && step > 0 && step < original && original < 2) {
      double age = armTicksToNs(now - full) * 1e-9;
      if (!mode && age >= 8) {
        limit(step);
        mode = 1;
        printf("[step] single tick control maximum=%.6f\n", max_step());
      } else if (mode == 1 && age >= 22) {
        limit(original);
        mode = 2;
        printf("[step] restored maximum=%.6f\n", max_step());
      }
    }
#endif
  }
}
#endif
