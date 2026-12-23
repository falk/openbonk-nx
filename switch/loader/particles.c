// Optional half-rate particle updates. Unity 2023.2.22f1's per-frame particle
// update prepares a job for every live system on UnityMain. The internal
// function takes a time scale, so a skipped frame's time goes into the next
// update: effects keep their speed and lifetime but move in larger steps.
#include "config.h"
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
static const uint32_t UPDATE_SYSTEMS_OFFSETS[] = {0x10101fc, 0xc0d180};
// Longest time one combined update may cover. Slower frames are never skipped.
#define LONGEST_STEP 0.070f
static void (*update)(float scale, float dt, void **systems, size_t count);
static float (*delta_time)(void);
static float pending;
static int interval = 1;
static bool playing_now;
#ifdef SD_LOG
static u64 spent;
static unsigned calls, skips;
static unsigned long long systems_seen;
#endif

static void update_systems(float scale, float dt, void **systems, size_t count) {
  // -1 asks for the engine's frame time. ParticleSystem.Simulate passes its own.
  if (dt == -1.0f) {
    float now = delta_time();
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
#ifdef SD_LOG
    calls++;
    systems_seen += count;
    u64 begin = armGetSystemTick();
    update(scale, dt, systems, count);
    spent += armGetSystemTick() - begin;
    return;
#endif
  }
  update(scale, dt, systems, count);
}

static bool install(void) {
  // str d12, [sp, #-0x90]! / stp d11, d10, [sp, #0x10] / stp d9, d8, [sp, #0x20]
  static const uint32_t expected[] = {0xfc170fec, 0x6d012beb, 0x6d0223e9};
  if (!g_unity || !g_il2cpp || !g_unity->rw_alias)
    return false;
  uintptr_t at = 0;
  for (size_t i = 0; i < sizeof UPDATE_SYSTEMS_OFFSETS / sizeof *UPDATE_SYSTEMS_OFFSETS; i++) {
    uintptr_t cand = g_unity->base + UPDATE_SYSTEMS_OFFSETS[i];
    if (!memcmp((const void *)cand, expected, sizeof expected)) {
      at = cand;
      break;
    }
  }
  if (!at)
    return false;
  void *(*resolve)(const char *) = (void *)so_sym(g_il2cpp, "il2cpp_resolve_icall");
  delta_time = resolve ? resolve("UnityEngine.Time::get_deltaTime") : NULL;
  if (!delta_time)
    return false;
  update = (void *)hook_arm64_replace(at, (uintptr_t)update_systems);
  return update != NULL;
}

// On UnityMain after each player loop.
void ob_particles(int playing) {
  static int state;
  playing_now = playing;
  if (!playing || state < 0)
    return;
  if (!state) {
    state = install() ? 1 : -1;
    REPORT("[particles] installed=%d\n", state > 0);
    interval = config.particle_interval;
    if (state < 0)
      return;
  }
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
