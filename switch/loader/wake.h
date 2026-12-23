// Cheaper futex sleep and wake for short engine jobs. Platform calls come from
// the includer, so test_wake.c can run the same protocol on Linux threads.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Threads in, or about to enter, a kernel wait, by hashed address. A collision
// only causes a wake call that was not needed.
static struct {
  _Alignas(64) int sleepers;
} wake_buckets[64];

static inline int *wake_sleepers(const uint32_t *word) {
  uint32_t h = (uint32_t)((uintptr_t)word >> 2) * 2654435761u;
  return &wake_buckets[h >> 26].sleepers;
}
// Call before the kernel's compare-and-sleep, and wake_leave after it.
//
// The waker changes the word and then reads the count. The waiter raises the
// count and then compares the word. Both are sequentially consistent: either
// the waker sees the sleeper, or the kernel sees the new word and returns.
static inline void wake_enter(const uint32_t *word) {
  __atomic_fetch_add(wake_sleepers(word), 1, __ATOMIC_SEQ_CST);
}
static inline void wake_leave(const uint32_t *word) {
  __atomic_fetch_sub(wake_sleepers(word), 1, __ATOMIC_SEQ_CST);
}
static inline bool wake_needed(const uint32_t *word) {
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  return __atomic_load_n(wake_sleepers(word), __ATOMIC_SEQ_CST) != 0;
}
// Watch the word briefly. True means it changed and the caller need not sleep.
static inline bool wake_spin(const uint32_t *word, uint32_t val, uint64_t budget, uint64_t (*clock)(void),
                             void (*give_way)(void)) {
  uint64_t start = clock();
  do {
    for (int i = 0; i < 32; i++) {
      if (__atomic_load_n(word, __ATOMIC_ACQUIRE) != val)
        return true;
#ifdef __aarch64__
      __asm__ volatile("yield");
#endif
    }
    give_way();
  } while (clock() - start < budget);
  return false;
}
