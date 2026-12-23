// Test builds only: what an address translation costs in a loaded image.
// Read one line from each of up to 4096 pages in random order, over and over.
// The lines fit in the L2 cache, so the time left is translation. On 4 KB pages
// most reads miss the TLB. On 2 MB pages none do.
#include "so_util.h"
#include <malloc.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
Handle so_own_process(void);
void page_probe(const char *name, uintptr_t base, size_t size) {
  static uint16_t order[4096], close[256];
  unsigned n = size / 4096 < 4096 ? size / 4096 : 4096, seed = 1;
  if (n < 512 || !__nxlink_host.s_addr)
    return;
  for (unsigned i = 0; i < n; i++)
    order[i] = i;
  for (unsigned i = n - 1; i; i--) {
    seed = seed * 1103515245u + 12345u;
    unsigned j = (seed >> 8) % (i + 1);
    uint16_t t = order[i];
    order[i] = order[j];
    order[j] = t;
  }
  for (unsigned i = 0, k = 0; i < n; i++)
    if (order[i] < 256)
      close[k++] = order[i];
  float ns[2];
  for (int wide = 0; wide < 2; wide++) {
    // First 256 pages, which the TLB can hold, then all of them.
    const uint16_t *list = wide ? order : close;
    unsigned count = wide ? n : 256, rounds = wide ? 24 : 24 * n / 256, warm = rounds / 6;
    uintptr_t next = 0;
    u64 begin = 0;
    for (unsigned round = 0; round < rounds; round++) {
      if (round == warm)
        begin = armGetSystemTick();
      for (unsigned k = 0; k < count; k++) {
        unsigned page = list[k];
        // The L2 cache picks a set from address bits 6-16. Pages supply bits
        // 12-16, so step the line once per 32 pages: 4096 reads then use every
        // set twice, and all of them stay cached.
        uint32_t v = *(volatile uint32_t *)(base + page * 4096ul + (page / 32 % 64) * 64 + next);
        __asm__ volatile("eor %0, %1, %1" : "=r"(next) : "r"((uintptr_t)v)); // always 0
      }
    }
    unsigned reads = (rounds - warm) * count;
    ns[wide] = (float)armTicksToNs(armGetSystemTick() - begin) / reads;
  }
  MemoryInfo info;
  u32 flags;
  svcQueryMemory(&info, &flags, base);
  printf("[pages] %s base=%lx offset_2mb=%lx near_ns=%.1f far_ns=%.1f pages=%u\n", name, (unsigned long)base,
         (unsigned long)(base & 0x1fffff), ns[0], ns[1], n);
}

// The same memory mapped at an address that allows 2 MB pages, one that allows
// only 64 KB pages, and one that forces 4 KB pages.
void page_probe_sizes(void) {
  enum { SIZE = 16 << 20 };
  static const struct {
    const char *name;
    size_t shift;
  } kinds[] = {{"region-2M", 0}, {"region-64K", 0x10000}, {"region-4K", 0x1000}, {"region-2M-again", 0}};
  if (!__nxlink_host.s_addr)
    return;
  void *source = memalign(0x200000, SIZE);
  if (!source)
    return;
  memset(source, 0, SIZE);
  armDCacheFlush(source, SIZE);
  for (int i = 0; i < 4; i++) {
    virtmemLock();
    uintptr_t raw = (uintptr_t)virtmemFindCodeMemory(SIZE + 0x400000, 0x1000);
    uintptr_t at = raw ? ((raw + 0x1fffff) & ~0x1ffffful) + kinds[i].shift : 0;
    VirtmemReservation *hold = at ? virtmemAddReservation((void *)at, SIZE) : NULL;
    virtmemUnlock();
    if (!hold)
      break;
    Result rc = svcMapProcessCodeMemory(so_own_process(), at, (u64)source, SIZE);
    if (R_SUCCEEDED(rc)) {
      rc = svcSetProcessMemoryPermission(so_own_process(), at, SIZE, Perm_Rw);
      if (R_SUCCEEDED(rc))
        page_probe(kinds[i].name, at, SIZE);
      svcUnmapProcessCodeMemory(so_own_process(), at, (u64)source, SIZE);
    }
    if (R_FAILED(rc))
      printf("[pages] %s failed %x\n", kinds[i].name, rc);
    virtmemLock();
    virtmemRemoveReservation(hold);
    virtmemUnlock();
  }
  free(source);
}
