// Cheaper script dispatch for Unity 2023.2.22f1. Every Update and FixedUpdate
// passes through these helpers before any game code runs. Results are unchanged.
#include "config.h"
#include "engine_scan.h"
#include "paths.h"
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
EngineText ob_engine_text(void);
#include "dispatch_core.h"

#ifdef DISPATCH_COMPARE
// Hook at both ends of the comparison: time the whole behaviour loops, scripts
// included, with Unity's helpers and with these.
// Offsets are those of the stock Release 0.1.45 libunity.so.
enum { UPDATE_LOOP = 0x68bbe8, FIXED_LOOP = 0x68be90 };
static bool matches(uint32_t at, const uint32_t code[4]) {
  return !memcmp((const void *)(g_unity->base + at), code, 16);
}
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

// Unity's code in memory. Hooks go in only while this is unmodified around them.
EngineText ob_engine_text(void) {
  for (int i = 0; g_unity && i < g_unity->phnum; i++) {
    const Elf64_Phdr *p = &g_unity->phdr[i];
    if (p->p_type == PT_LOAD && p->p_flags & PF_X)
      return (EngineText){(const uint32_t *)(g_unity->base + p->p_vaddr), p->p_filesz / 4};
  }
  return (EngineText){0};
}
// After scheduling each particle system, Unity sends its GameObject the message
// OnParticleUpdateJobScheduled, asking every script on it. This game has no such
// method. The result is unused, so the call can go.
static bool drop_particle_message(EngineText t) {
  uint32_t nop = 0xd503201f;
  size_t update, call;
  return find_particle_update(t, &update) && find_particle_message(t, update, &call) &&
         !so_write_code((void *)(t.code + call), &nop, sizeof nop);
}
// Unity stops the main thread at the start of each frame until the render thread
// has finished the last one, only to read the display's timing. Markers count up
// by one, so wait for the marker before: the render thread may then finish that
// frame while this one starts, and never falls more than one frame behind.
// Only safe with the buffer lock below.
static size_t frame_wait;
static bool overlap_frames(EngineText t, bool on) {
  uint32_t code = on ? 0x51000401 : 0x2a0003e1; // sub w1, w0, #1 : mov w1, w0
  return frame_wait && !so_write_code((void *)(t.code + frame_wait), &code, sizeof code);
}

// The submit thread returns old buffer memory to queues the render thread takes
// from, without a lock. Unity's wait gave it time to finish; overlapped frames do
// not, and the render thread then took a null. Recursive: prune calls give, and
// take and destroy may release what they hold. Nothing inside waits for a thread.
static RMutex buffer_lock;
static bool buffers_locked;
static void *(*unity_take)(void *);
static void (*unity_give[2])(void *), (*unity_destroy)(void *);
static uint64_t (*unity_prune)(void *, uint64_t);
#ifdef OVERLAP_COMPARE
// How often one thread is in the queues while another wants them.
static _Atomic unsigned locks, collisions;
int ob_particle_turns = -1;
static void lock_buffers(void) {
  locks++;
  if (!rmutexTryLock(&buffer_lock)) {
    collisions++;
    rmutexLock(&buffer_lock);
  }
}
#else
#define lock_buffers() rmutexLock(&buffer_lock)
#endif
#define LOCKED(call) (lock_buffers(), call, rmutexUnlock(&buffer_lock))
static void *take_buffer(void *b) {
  void *r;
  LOCKED(r = unity_take(b));
  return r;
}
static void give_buffer(void *b) { LOCKED(unity_give[0](b)); }
static void give_buffer_base(void *b) { LOCKED(unity_give[1](b)); }
static void destroy_buffer(void *b) { LOCKED(unity_destroy(b)); }
static uint64_t prune_list(void *list, uint64_t frame) {
  uint64_t r;
  LOCKED(r = unity_prune(list, frame));
  return r;
}
// Called when libunity.so is loaded and none of its threads run yet.
void ob_buffer_lock(void) {
  BufferCode b;
  if (config.fast_dispatch != 1 || !g_unity || !g_unity->rw_alias)
    return;
  EngineText t = ob_engine_text();
#define HOOK(at, fn) (void *)hook_arm64_replace((uintptr_t)(t.code + (at)), (uintptr_t)(fn))
  if (!find_buffer_queue(t, &b))
    return;
  unity_take = HOOK(b.take, take_buffer);
  unity_give[0] = HOOK(b.give, give_buffer);
  unity_give[1] = HOOK(b.give_base, give_buffer_base);
  unity_destroy = HOOK(b.destroy, destroy_buffer);
  unity_prune = HOOK(b.prune, prune_list);
#undef HOOK
  buffers_locked = unity_take && unity_give[0] && unity_give[1] && unity_destroy && unity_prune;
}

static bool install(void) {
  DispatchCode d;
  if (!g_unity || !g_unity->rw_alias)
    return false;
  EngineText t = ob_engine_text();
  if (!find_dispatch(t, &d))
    return false;
  // Before the hooks: the particle update may be replaced by ob_particles.
  bool dropped = drop_particle_message(t);
  REPORT("[dispatch] particle message dropped=%d\n", dropped);
  (void)dropped;
  bool overlapped = buffers_locked && find_frame_wait(t, &frame_wait) && overlap_frames(t, true);
  REPORT("[dispatch] buffers locked=%d frames overlap=%d\n", buffers_locked, overlapped);
  (void)overlapped;
  release_weak = (void *)(t.code + d.release_weak);
#ifdef DISPATCH_COMPARE
  static const uint32_t loop[] = {0xd10143ff, 0xf9001bfe, 0xa9044ff4, 0xaa0003f3};
  if (!matches(UPDATE_LOOP, loop) || !matches(FIXED_LOOP, loop))
    return false;
  loops[0] = (void *)hook_arm64_replace(g_unity->base + UPDATE_LOOP, (uintptr_t)update_loop);
  loops[1] = (void *)hook_arm64_replace(g_unity->base + FIXED_LOOP, (uintptr_t)fixed_loop);
  unity_cancelled = (void *)hook_arm64_replace((uintptr_t)(t.code + d.cancelled), (uintptr_t)cancelled_switch);
  prefetching = native;
#else
  hook_arm64((uintptr_t)(t.code + d.cancelled), (uintptr_t)cancelled);
#endif
  hook_arm64((uintptr_t)(t.code + d.list_next), (uintptr_t)list_next);
  return true;
}

// On UnityMain between player loops, so no loop is running while hooks change.
void ob_script_dispatch(int playing) {
  static int state;
  if (playing && !state) {
    state = install() ? 1 : -1;
    REPORT("[dispatch] installed=%d\n", state > 0);
  }
#ifdef OVERLAP_COMPARE
  // Blocks of 120 frames in ABBA order; a second run starts with B ('1').
  // 'n': on throughout. 'p' and 'P': on throughout, and compare the particle
  // update in turns in the same way.
  extern _Atomic unsigned ob_play_frames;
  extern int ob_particle_turns;
  static int phase = -1, now_on = -1, particles = -1;
  if (!playing || state != 1)
    return;
  if (phase < 0) {
    char path[512];
    snprintf(path, sizeof path, "%s/ob-overlap.txt", path_base());
    FILE *f = fopen(path, "r");
    int c = f ? fgetc(f) : '0';
    phase = c == 'n' || c == 'p' || c == 'P' ? 2 : c == '1';
    particles = c == 'P' ? 1 : c == 'p' ? 0 : -1;
    if (f)
      fclose(f);
  }
  unsigned window = ob_play_frames / 120;
  int on = phase == 2 || (window % 4 == 1 || window % 4 == 2) != phase;
  if (particles >= 0)
    ob_particle_turns = (window % 4 == 1 || window % 4 == 2) != particles;
  static unsigned counted;
  if (window != counted) {
    extern void ob_particle_load(unsigned *systems, float *ms);
    unsigned systems;
    float ms;
    ob_particle_load(&systems, &ms);
    REPORT("[particles] window=%u systems=%.1f ms=%.3f\n", counted, systems / 120.0f, ms / 120);
    REPORT("[locks] window=%u locks=%u collisions=%u\n", counted, locks, collisions);
    counted = window;
  }
  if (on != now_on) {
    bool ok = overlap_frames(ob_engine_text(), on);
    REPORT("[overlap] window=%u on=%d ok=%d\n", window, on, ok);
    now_on = on;
  }
#endif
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
