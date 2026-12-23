// Debug/Profile only. Collect PCs in memory, then send compact packets to
// nxlink after both threads have resumed. No symbol lookup under suspension.
#ifdef SD_LOG
#include "so_util.h"
#include <netinet/in.h>
#include <stdio.h>
#include <switch.h>

extern int bonk_playing(void);
extern so_module *g_unity, *g_il2cpp;
extern char _start[], __end__[];
static Thread sampler;
static Handle main_thread, presenter;
static unsigned presents;
static bool enabled, stacks;
// Unity omits frame pointers. With "cpu_sample stacks", keep the registers and
// every stack word that points into code or the stack itself. cpu_stacks.py
// unwinds them offline with the libraries' own unwind tables.
enum { STACK_SAMPLES = 400, STACK_WORDS = 72, STACK_BYTES = 0xc000 };
typedef struct {
  u16 slot;
  u8 kind; // index into kinds
  u32 value;
} StackWord;
typedef struct {
  StackWord pc, lr, fp, words[STACK_WORDS];
  int n;
} StackSample;
static const char kinds[] = "xuins"; // none, libunity, libil2cpp, NRO, stack
static StackSample stack_samples[STACK_SAMPLES];
static uintptr_t stack_lo, stack_hi;
static StackWord classify(uintptr_t v, uintptr_t sp) {
  if (v - g_unity->base < g_unity->size)
    return (StackWord){0, 1, v - g_unity->base};
  if (v - g_il2cpp->base < g_il2cpp->size)
    return (StackWord){0, 2, v - g_il2cpp->base};
  if (v >= (uintptr_t)_start && v < (uintptr_t)__end__)
    return (StackWord){0, 3, v - (uintptr_t)_start};
  if (v >= sp && v < stack_hi)
    return (StackWord){0, 4, v - sp};
  return (StackWord){0};
}
// The target is paused: its stack cannot change under this read.
static void keep_stack(StackSample *s, const ThreadContext *ctx) {
  uintptr_t sp = ctx->sp;
  s->n = 0;
  s->pc = classify(ctx->pc.x, sp);
  s->lr = classify(ctx->lr, sp);
  s->fp = classify(ctx->fp, sp);
  if (sp < stack_lo || sp >= stack_hi || (sp & 7))
    return;
  uintptr_t end = stack_hi - sp > STACK_BYTES ? sp + STACK_BYTES : stack_hi;
  for (uintptr_t p = sp; p < end && s->n < STACK_WORDS; p += 8) {
    StackWord w = classify(*(const uintptr_t *)p, sp);
    // Saved frame pointers matter only near the top. Some engine jobs keep
    // buffers of 24 KB on the stack, so look for return addresses far beyond.
    if (w.kind && (w.kind != 4 || p - sp < 4096)) {
      w.slot = p - sp;
      s->words[s->n++] = w;
    }
  }
}
static void send_stacks(unsigned id, unsigned count, const char *tag) {
  char line[1400];
  for (unsigned i = 0; i < count; ++i) {
    const StackSample *s = &stack_samples[i];
    int len = snprintf(line, sizeof line, "[%s] %u %c%x %c%x %c%x", tag, id, kinds[s->pc.kind], s->pc.value,
                       kinds[s->lr.kind], s->lr.value, kinds[s->fp.kind], s->fp.value);
    for (int j = 0; j < s->n; ++j)
      len += snprintf(line + len, sizeof line - len, " %x:%c%x", s->words[j].slot, kinds[s->words[j].kind],
                      s->words[j].value);
    puts(line);
  }
}

void ob_present_thread(void) {
  if (!__atomic_load_n(&enabled, __ATOMIC_ACQUIRE))
    return;
  __atomic_store_n(&presenter, threadGetCurHandle(), __ATOMIC_RELEASE);
  __atomic_fetch_add(&presents, 1, __ATOMIC_RELAXED);
}

static u64 ticks(Handle h) {
  u64 t;
  u32 type = hosversionAtLeast(13, 0, 0) ? InfoType_ThreadTickCount : InfoType_ThreadTickCountDeprecated;
  return R_SUCCEEDED(svcGetInfo(&t, type, h, TickCountInfo_Total)) ? t : 0;
}

static uintptr_t pc_at(Handle h, StackSample *keep) {
  if (R_FAILED(svcSetThreadActivity(h, ThreadActivity_Paused)))
    return 0;
  ThreadContext ctx;
  Result rc = svcGetThreadContext3(&ctx, h);
  if (keep && R_SUCCEEDED(rc))
    keep_stack(keep, &ctx);
  svcSetThreadActivity(h, ThreadActivity_Runnable);
  return R_SUCCEEDED(rc) ? ctx.pc.x : 0;
}

static void collect(void *unused) {
  (void)unused;
  static uintptr_t pcs[2][1024];
  unsigned id = 0, turn = 0;
  const uintptr_t main_lo = stack_lo, main_hi = stack_hi;
  for (;;) {
    svcSleepThread(300000000);
    Handle threads[] = {main_thread, __atomic_load_n(&presenter, __ATOMIC_ACQUIRE)};
    if (!bonk_playing() || !threads[1])
      continue;
    // With stacks, look at a job worker in every fourth window. It replaces the
    // main thread there and gets a tag of its own.
    extern int pthr_find(const char *, Handle *, uintptr_t *, uintptr_t *);
    const char *tag = "stk";
    stack_lo = main_lo;
    stack_hi = main_hi;
    if (stacks && turn++ % 4 == 3) {
      char name[16];
      snprintf(name, sizeof name, "Job.worker %u", turn / 4 % 3);
      if (pthr_find(name, &threads[0], &stack_lo, &stack_hi))
        tag = turn / 4 % 3 == 0 ? "wk0" : turn / 4 % 3 == 1 ? "wk1" : "wk2";
      else
        continue;
    }
    int count = threads[0] == threads[1] ? 1 : 2;
    unsigned start = __atomic_load_n(&presents, __ATOMIC_RELAXED);
    u64 t0 = armGetSystemTick(), before[2] = {ticks(threads[0]), ticks(threads[1])};
    unsigned n = 0;
    while (n < (stacks ? STACK_SAMPLES : 1024) && armTicksToNs(armGetSystemTick() - t0) < 2000000000ull && bonk_playing() &&
           threads[1] == __atomic_load_n(&presenter, __ATOMIC_ACQUIRE)) {
      for (int i = 0; i < count; ++i)
        {
        StackSample *keep = stacks && !i ? &stack_samples[n] : NULL;
        if (keep)
          *keep = (StackSample){0};
        pcs[i][n] = pc_at(threads[i], keep);
      }
      ++n;
      svcSleepThread(1800000 + armGetSystemTick() % 400001);
    }
    u64 after[2] = {ticks(threads[0]), ticks(threads[1])};
    unsigned frames = __atomic_load_n(&presents, __ATOMIC_RELAXED) - start;
    u64 elapsed = armTicksToNs(armGetSystemTick() - t0);
    if (n < 200 || !frames)
      continue;
    ++id;
    if (stacks)
      send_stacks(id, n, tag);
    if (tag[0] == 'w') { // no [cpu] line: those describe the main thread
      printf("[worker] %u %s cpu_pct=%.1f frames=%u\n", id, tag,
             elapsed && after[0] >= before[0] ? 100.0 * armTicksToNs(after[0] - before[0]) / elapsed : 0, frames);
      continue;
    }
    for (int i = 0; i < count; ++i) {
      unsigned unity = 0, il = 0, missing = 0, other = 0, nr = 0;
      char packet[480];
      int len = 0;
      for (unsigned j = 0; j < n; ++j) {
        uintptr_t pc = pcs[i][j];
        if (!pc)
          ++missing;
        else if (pc - g_unity->base < g_unity->size)
          ++unity;
        else if (pc - g_il2cpp->base < g_il2cpp->size)
          ++il;
        else if (pc >= (uintptr_t)_start && pc < (uintptr_t)__end__) {
          ++nr;
          len += snprintf(packet + len, sizeof packet - len, " %lx", (unsigned long)(pc - (uintptr_t)_start));
          if (len > 440) {
            printf("[pcs] %u %d%s\n", id, i, packet);
            len = 0;
          }
        } else
          ++other;
      }
      if (len)
        printf("[pcs] %u %d%s\n", id, i, packet);
      u64 cpu = before[i] && after[i] >= before[i] ? armTicksToNs(after[i] - before[i]) : 0;
      printf("[cpu] %u %d frames=%u ns=%lu cpu=%lu unity=%u il=%u other=%u missing=%u nro=%u\n", id, i,
             frames, (unsigned long)elapsed, (unsigned long)cpu, unity, il, other, missing, nr);
    }
  }
}

void ob_sample_start(int with_stacks) {
  if (!__nxlink_host.s_addr || __atomic_load_n(&enabled, __ATOMIC_RELAXED))
    return;
  main_thread = threadGetCurHandle();
  extern void pthr_current_stack(uintptr_t *, uintptr_t *);
  pthr_current_stack(&stack_lo, &stack_hi);
  stacks = with_stacks && stack_lo < stack_hi;
  if (R_SUCCEEDED(threadCreate(&sampler, collect, NULL, NULL, 0x8000, 0x2a, 2)))
    if (R_SUCCEEDED(threadStart(&sampler)))
      __atomic_store_n(&enabled, true, __ATOMIC_RELEASE);
}
#endif
