// Settings and measurements for wake.h. libc_shim.c holds the futex calls.
#include "config.h"
#include "so_util.h"
#include <stdbool.h>
#include <stdio.h>
#include <switch.h>
#ifdef SD_LOG
#include <netinet/in.h>
#endif
// Nanoseconds an idle thread on cores 1 and 2 watches its word. 0 sleeps at
// once and always signals, as before.
int wake_budget_ns;
unsigned wake_sent, wake_skipped, wake_caught, wake_slept;

void wake_configure(void) {
  int us = config.worker_spin_us;
  __atomic_store_n(&wake_budget_ns, us > 0 && us <= 200 ? us * 1000 : 0, __ATOMIC_RELEASE);
}

#ifdef WAKE_COMPARE
unsigned long long ob_command_bytes; // set with each frame report
// On UnityMain between player loops. Two-second blocks in ABBA order.
void ob_wake(int playing) {
  extern _Atomic int ob_count;
  static u64 start, cpu;
  static unsigned loops, block;
  static unsigned long long enemies;
  static int full;
  if (!playing)
    return;
  u64 now = armGetSystemTick(), used = 0;
  svcGetInfo(&used, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, TickCountInfo_Total);
  if (!start) {
#ifdef SD_LOG
    extern so_module *g_unity, *g_il2cpp;
    extern void page_probe(const char *, uintptr_t, size_t);
    extern void page_probe_sizes(void);
    page_probe_sizes();
    page_probe("libunity", g_unity->base, g_unity->text_size);
    page_probe("libil2cpp", g_il2cpp->base, g_il2cpp->text_size);
    now = armGetSystemTick();
#endif
    full = config.worker_spin_us * 1000;
    __atomic_store_n(&wake_budget_ns, 0, __ATOMIC_RELEASE);
    wake_sent = wake_skipped = wake_caught = wake_slept = 0;
    start = now;
    cpu = used;
  }
  loops++;
  enemies += ob_count;
  if (armTicksToNs(now - start) < 2000000000ull)
    return;
#ifdef SD_LOG
  if (__nxlink_host.s_addr)
    printf("[wake] spin_us=%d loops=%u ms=%.3f main_cpu_ms=%.3f sent=%.1f skipped=%.1f caught=%.1f slept=%.1f "
           "enemies=%.1f\n",
           wake_budget_ns / 1000, loops, armTicksToNs(now - start) / 1e6 / loops,
           armTicksToNs(used - cpu) / 1e6 / loops, (double)wake_sent / loops, (double)wake_skipped / loops,
           (double)wake_caught / loops, (double)wake_slept / loops, (double)enemies / loops);
#endif
#ifdef SD_LOG
  extern void pthr_gc_report(unsigned *, float *, float *);
  extern so_module *g_il2cpp;
  static int64_t (*heap)(void), (*live)(void);
  if (!heap) {
    heap = (void *)so_sym(g_il2cpp, "il2cpp_gc_get_heap_size");
    live = (void *)so_sym(g_il2cpp, "il2cpp_gc_get_used_size");
  }
  unsigned collections;
  float total, longest;
  pthr_gc_report(&collections, &total, &longest);
  if (__nxlink_host.s_addr && (collections || block % 8 == 0))
    printf("[pause] collections=%u total_ms=%.1f longest_ms=%.1f heap_mb=%.1f used_mb=%.1f\n", collections, total,
           longest, heap ? heap() / 1048576.0 : 0, live ? live() / 1048576.0 : 0);
  if (__nxlink_host.s_addr && block % 4 == 0) {
    extern unsigned long long vkdkDeviceMemoryBytes(void);
    extern void vmem_stats(size_t *, size_t *);
    extern void big_stats(size_t *, size_t *, size_t *, size_t *, size_t *, uintptr_t *);
    size_t committed = 0, region, in_use, peak, largest, room;
    uintptr_t top;
    vmem_stats(NULL, &committed);
    big_stats(&region, &in_use, &peak, &largest, &room, &top);
    printf("[memory] gpu_mb=%llu command_mb=%llu unity_mb=%zu big_in_use_mb=%zu room_mb=%zu\n", vkdkDeviceMemoryBytes() >> 20, ob_command_bytes >> 20,
           committed >> 20, in_use >> 20, (region - in_use + room) >> 20);
  }
#endif
  block++;
  __atomic_store_n(&wake_budget_ns, block % 4 == 1 || block % 4 == 2 ? full : 0, __ATOMIC_RELEASE);
  wake_sent = wake_skipped = wake_caught = wake_slept = loops = 0;
  enemies = 0;
  start = now;
  cpu = used;
}
#endif
