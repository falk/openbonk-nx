// Cheaper script dispatch for Unity 2023.2.22f1. Every Update and FixedUpdate
// passes through these helpers before any game code runs. Results are unchanged.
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

extern so_module *g_unity;
typedef struct {
  uint32_t particle_message;
  uint32_t send_message;
  uint32_t particle_ldr;
  uint32_t cancelled;
  uint32_t list_next;
  uint32_t release_weak;
} DispatchLayout;
static const DispatchLayout LAYOUTS[] = {
  // Stock Release 0.1.45 libunity.so
  {0x1016180, 0x66fde4, 0xf942f421, 0x89ab84, 0x68bd3c, 0x16993b0},
  // Switch-tuned Master StripEngineCode libunity.so
  {0xc11550, 0x402134, 0xf9427c21, 0x5dfb0c, 0x41d6d0, 0x1170c20},
};
enum { CANCELLED = 0x89ab84, LIST_NEXT = 0x68bd3c };

#include "dispatch_core.h"

#ifdef DISPATCH_COMPARE
// Hook at both ends of the comparison: time the whole behaviour loops, scripts
// included, with Unity's helpers and with these.
enum { UPDATE_LOOP = 0x68bbe8, FIXED_LOOP = 0x68be90 };
static bool native;
static bool (*unity_cancelled)(const char *);
static u64 spent[2];
static unsigned calls[2], checks;
static void (*loops[2])(void *);
static bool cancelled_switch(const char *b) {
  checks++;
  return native ? cancelled(b) : unity_cancelled(b);
}
static void timed(int i, void *manager) {
  u64 begin = armGetSystemTick();
  loops[i](manager);
  spent[i] += armGetSystemTick() - begin;
  calls[i]++;
}
static void update_loop(void *m) { timed(0, m); }
static void fixed_loop(void *m) { timed(1, m); }
#endif

static bool matches(uint32_t at, const uint32_t code[4]) {
  return !memcmp((const void *)(g_unity->base + at), code, 16);
}
// After scheduling each particle system, Unity sends its GameObject the message
// OnParticleUpdateJobScheduled, asking every script on it. This game has no such
// method. The result is unused, so the call can go.
static bool drop_particle_message(const DispatchLayout *l) {
  // ldr x1, [x1, #imm] / add x2, sp, #0x28 / mov x0, x24 / bl SendMessage
  const uint32_t expected[] = {l->particle_ldr, 0x9100a3e2, 0xaa1803e0};
  uint8_t *call = (uint8_t *)(g_unity->base + l->particle_message);
  uint32_t now, nop = 0xd503201f;
  uint32_t bl = 0x94000000 | (((int32_t)(l->send_message - l->particle_message) >> 2) & 0x3ffffff);
  memcpy(&now, call, sizeof now);
  return !memcmp(call - 12, expected, sizeof expected) && now == bl && !so_write_code(call, &nop, sizeof nop);
}
static bool install(void) {
  static const uint32_t check[] = {0xd100c3ff, 0xf9000bfe, 0xa9024ff4, 0x91034000};
  static const uint32_t next[] = {0xaa0003e8, 0xf9400400, 0xeb08001f, 0x540003a0};
  if (!g_unity || !g_unity->rw_alias)
    return false;
  const DispatchLayout *l = NULL;
  for (size_t i = 0; i < sizeof LAYOUTS / sizeof *LAYOUTS; i++) {
    if (matches(LAYOUTS[i].cancelled, check) && matches(LAYOUTS[i].list_next, next)) {
      l = &LAYOUTS[i];
      break;
    }
  }
  if (!l)
    return false;
  release_weak = (void *)(g_unity->base + l->release_weak);
#ifdef DISPATCH_COMPARE
  static const uint32_t loop[] = {0xd10143ff, 0xf9001bfe, 0xa9044ff4, 0xaa0003f3};
  if (!matches(UPDATE_LOOP, loop) || !matches(FIXED_LOOP, loop))
    return false;
  loops[0] = (void *)hook_arm64_replace(g_unity->base + UPDATE_LOOP, (uintptr_t)update_loop);
  loops[1] = (void *)hook_arm64_replace(g_unity->base + FIXED_LOOP, (uintptr_t)fixed_loop);
  unity_cancelled = (void *)hook_arm64_replace(g_unity->base + l->cancelled, (uintptr_t)cancelled_switch);
  prefetching = native;
#else
  hook_arm64(g_unity->base + l->cancelled, (uintptr_t)cancelled);
#endif
  hook_arm64(g_unity->base + l->list_next, (uintptr_t)list_next);
  bool dropped = drop_particle_message(l);
  REPORT("[dispatch] particle message dropped=%d\n", dropped);
  (void)dropped;
  return true;
}

// On UnityMain between player loops, so no loop is running while hooks change.
void ob_script_dispatch(int playing) {
  static int state;
  if (playing && !state) {
    state = install() ? 1 : -1;
    REPORT("[dispatch] installed=%d\n", state > 0);
  }
#ifdef DISPATCH_COMPARE
  // One-second blocks in ABBA order.
  static u64 start;
  static unsigned frames, block;
  if (!playing || state != 1)
    return;
  u64 now = armGetSystemTick();
  if (!start) {
    start = now;
    spent[0] = spent[1] = calls[0] = calls[1] = checks = frames = 0;
  }
  frames++;
  if (armTicksToNs(now - start) < 1000000000ull)
    return;
  REPORT("[dispatch] native=%d frames=%u update_us=%.1f fixed_us=%.1f ticks=%u checks=%.1f\n", native, frames,
         calls[0] ? armTicksToNs(spent[0]) / 1e3 / calls[0] : 0,
         calls[1] ? armTicksToNs(spent[1]) / 1e3 / calls[1] : 0, calls[1], (double)checks / frames);
  spent[0] = spent[1] = calls[0] = calls[1] = checks = frames = 0;
  block++;
  prefetching = native = block % 4 == 1 || block % 4 == 2;
  start = now;
#endif
}
