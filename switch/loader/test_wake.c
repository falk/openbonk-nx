// Lost-wake stress for wake.h, with real futexes and no timeout to hide one.
#define _GNU_SOURCE
#include "wake.h"
#include <linux/futex.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static uint64_t now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000ull + t.tv_nsec;
}
static void give(void) { sched_yield(); }
static uint32_t ping, pong;
static long skipped, sent, spun, slept;
static uint64_t budget;
static void wait_change(uint32_t *w, uint32_t v) {
  while (__atomic_load_n(w, __ATOMIC_ACQUIRE) == v) {
    if (budget && wake_spin(w, v, budget, now, give)) {
      __atomic_fetch_add(&spun, 1, __ATOMIC_RELAXED);
      return;
    }
    wake_enter(w);
    syscall(SYS_futex, w, FUTEX_WAIT_PRIVATE, v, NULL, NULL, 0);
    wake_leave(w);
    __atomic_fetch_add(&slept, 1, __ATOMIC_RELAXED);
  }
}
static void change(uint32_t *w) {
  __atomic_fetch_add(w, 1, __ATOMIC_RELEASE);
  if (wake_needed(w)) {
    syscall(SYS_futex, w, FUTEX_WAKE_PRIVATE, 1, NULL, NULL, 0);
    __atomic_fetch_add(&sent, 1, __ATOMIC_RELAXED);
  } else
    __atomic_fetch_add(&skipped, 1, __ATOMIC_RELAXED);
}
enum { ROUNDS = 300000 };
static void *echo(void *p) {
  (void)p;
  for (uint32_t i = 0; i < ROUNDS; i++) {
    wait_change(&ping, i);
    change(&pong);
  }
  return NULL;
}
int main(void) {
  alarm(50); // a lost wake hangs, and this turns it into a failure
  static const uint64_t budgets[] = {0, 300, 3000, 40000};
  for (int b = 0; b < 4; b++) {
    budget = budgets[b];
    ping = pong = 0;
    skipped = sent = spun = slept = 0;
    pthread_t t;
    if (pthread_create(&t, NULL, echo, NULL))
      return 1;
    unsigned seed = b;
    for (uint32_t i = 0; i < ROUNDS; i++) {
      for (volatile int k = rand_r(&seed) % 300; k > 0; k--) {
      }
      change(&ping);
      wait_change(&pong, i);
    }
    pthread_join(t, NULL);
    for (int i = 0; i < 64; i++)
      if (wake_buckets[i].sleepers)
        return 2;
    printf("spin %5lu ns: wakes sent %ld skipped %ld, spun %ld slept %ld\n", (unsigned long)budget, sent, skipped,
           spun, slept);
  }
  puts("no lost wakes");
  return 0;
}
