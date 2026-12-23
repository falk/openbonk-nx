// Half-rate particle updates. Unity 2023.2.22f1's per-frame particle update
// prepares a job for every live system on UnityMain. The internal function takes
// a time scale, so a skipped frame's time goes into the next update: effects keep
// their speed and lifetime but move in larger steps. particles_core.h picks the
// systems for each frame.
#include "config.h"
#include "engine_scan.h"
#include "particles_core.h"
#include "so_util.h"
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

extern so_module *g_unity, *g_il2cpp;
EngineText ob_engine_text(void);
static ParticleUpdate update;
static ParticleMark mark;
static float (*delta_time)(void);
static ParticleTurns turns;
static bool in_turns; // false: the engine's fields are not where we expect them
static float pending; // then every system skips the same frame
static int interval = 1;
static bool playing_now;
#ifdef SD_LOG
static u64 spent;
static unsigned calls, skips;
static unsigned long long systems_seen;
#endif

static void run(float scale, float dt, void **systems, size_t count) {
#ifdef SD_LOG
  calls++;
  systems_seen += count;
  u64 begin = armGetSystemTick();
  update(scale, dt, systems, count);
  spent += armGetSystemTick() - begin;
#else
  update(scale, dt, systems, count);
#endif
}
static void update_systems(float scale, float dt, void **systems, size_t count) {
  // -1 asks for the engine's frame time. ParticleSystem.Simulate passes its own.
  if (dt != -1.0f) {
    update(scale, dt, systems, count);
    return;
  }
  float now = delta_time();
  if (in_turns) {
    update_in_turns(&turns, run, mark, scale, dt, now, interval != 2 || !playing_now, systems, count);
    return;
  }
  if (interval == 2 && playing_now && now > 0 && pending == 0 && 2 * now <= LONGEST_STEP) {
    pending = now;
#ifdef SD_LOG
    skips++;
#endif
    return;
  }
  if (pending > 0 && now > 0)
    scale *= (pending + now) / now;
  // Time stopped before the next update: keep the debt until it resumes.
  if (now > 0)
    pending = 0;
  run(scale, dt, systems, count);
}

static bool install(void) {
  size_t at = 0;
  if (!g_unity || !g_il2cpp || !g_unity->rw_alias)
    return false;
  EngineText t = ob_engine_text();
  if (!find_particle_update(t, &at))
    return false;
  void *(*resolve)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
  delta_time = resolve ? resolve("UnityEngine.Time::get_deltaTime") : NULL;
  if (!delta_time)
    return false;
  size_t marking;
  in_turns = find_particle_fields(t, at, &marking);
  if (in_turns)
    mark = (void *)(t.code + marking);
  update = (void *)hook_arm64_replace((uintptr_t)(t.code + at), (uintptr_t)update_systems);
  return update != NULL;
}

#ifdef OVERLAP_COMPARE
// Since the last call: particle systems updated and the time it took, for the test log.
void ob_particle_load(unsigned *systems, float *ms) {
  *systems = systems_seen;
  *ms = armTicksToNs(spent) / 1e6f;
  systems_seen = spent = 0;
}
#endif

// On UnityMain after each player loop.
void ob_particles(int playing) {
  static int state;
  playing_now = playing;
  if (!playing || state < 0)
    return;
  if (!state) {
    state = install() ? 1 : -1;
    REPORT("[particles] installed=%d in_turns=%d\n", state > 0, in_turns);
    interval = config.particle_interval;
    if (state < 0)
      return;
  }
#ifdef OVERLAP_COMPARE
  // ob_particle_turns: -1 as shipped, else whether to update in turns (dispatch.c).
  extern int ob_particle_turns;
  static bool known;
  known |= in_turns;
  bool want = known && ob_particle_turns != 0;
  if (want != in_turns) { // hand the time owed over
    if (want)
      turns.owed[0] = turns.owed[1] = pending;
    else
      pending = turns.owed[0] > turns.owed[1] ? turns.owed[0] : turns.owed[1];
    in_turns = want;
  }
#endif
#ifdef PARTICLE_COMPARE
  // Six-second blocks in the order off, on, on, off.
  extern _Atomic int ob_count;
  static u64 start, last, longest;
  static unsigned loops;
  static unsigned long long enemies;
  static int block;
  u64 now = armGetSystemTick();
  if (!start)
    start = last = now;
  loops++;
  enemies += ob_count;
  if (now - last > longest)
    longest = now - last;
  last = now;
  u64 ns = armTicksToNs(now - start);
  if (ns < 6000000000ull)
    return;
  REPORT("[particles] block=%d interval=%d loops=%u ms=%.3f longest=%.1f update_ms=%.3f calls=%u skips=%u "
         "systems=%.1f enemies=%.1f\n",
         block, interval, loops, ns / 1e6 / loops, armTicksToNs(longest) / 1e6,
         armTicksToNs(spent) / 1e6 / loops, calls, skips, calls ? (double)systems_seen / calls : 0,
         (double)enemies / loops);
  spent = systems_seen = enemies = longest = 0;
  calls = skips = loops = 0;
  block++;
  interval = block % 4 == 1 || block % 4 == 2 ? 2 : 1;
  start = now;
#endif
}
