// Find engine functions by their machine code. Unity strips and links libunity.so
// again for every game build, so any C# change can move them.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ANY_CALL 0x94000000u // matches a bl to any address
typedef struct {
  const uint32_t *code;
  size_t words;
} EngineText;

static inline bool is_call(uint32_t w) { return w >> 26 == 0x25; }
// Index of the called instruction, relative to the start of the text.
static inline size_t call_target(const uint32_t *code, size_t at) {
  return at + ((int32_t)(code[at] << 6) >> 6);
}
static inline bool code_matches(const uint32_t *at, const uint32_t *sig, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (sig[i] == ANY_CALL ? !is_call(at[i]) : at[i] != sig[i])
      return false;
  return true;
}
// Collect up to max matches of sig in [from, to). Returns how many there are.
static inline size_t scan_code(EngineText t, size_t from, size_t to, const uint32_t *sig, size_t n, size_t *out,
                        size_t max) {
  size_t found = 0;
  if (to > t.words)
    to = t.words;
  for (size_t i = from; i + n <= to; i++)
    if (t.code[i] == sig[0] && code_matches(t.code + i, sig, n)) {
      if (found < max)
        out[found] = i;
      found++;
    }
  return found;
}

// The per-frame update of all live particle systems.
static inline bool find_particle_update(EngineText t, size_t *at) {
  static const uint32_t sig[] = {0xfc170fec, 0x6d012beb, 0x6d0223e9, 0xa9037bfd, 0xa9046ffc, 0xa90567fa,
                                 0xa9065ff8, 0xa90757f6, 0xa9084ff4, 0x9100c3fd, 0xd101c3ff};
  return scan_code(t, 0, t.words, sig, sizeof sig / 4, at, 1) == 1;
}

// What particles_core.h relies on. The code after the update must read the collision
// and trigger switches, the emitted-by-another flag and the emits-others switch at the
// offsets it uses. mark is the function that sets that flag.
static inline bool particle_fields_in_range(EngineText t, size_t update, size_t words, size_t *mark) {
  static const uint32_t trigger[] = {0xf9402308, 0x52823c09, 0x38696909},
                        collision[] = {0x397f2109, 0x34fffe49, 0xb94fcd08, 0x7100051f},
                        child[] = {0xf9401f08, 0xaa1703e1, 0x3900811f},
                        children[] = {0x52824509, 0xf81f83a8, 0xf9402008, 0x38696909},
                        marking[] = {0xaa1403f7, 0xf84086a0, ANY_CALL, 0xf10006f7, 0x54ffffa1};
  size_t at, call;
#define ONE(sig, out) (scan_code(t, update, update + words, sig, sizeof sig / 4, out, 1) == 1)
  if (!ONE(trigger, &at) || !ONE(collision, &at) || !ONE(child, &at) || !ONE(marking, &call) || !ONE(children, &at))
    return false;
#undef ONE
  *mark = call_target(t.code, call + 2);
  return *mark < at && at < *mark + 16; // it begins with the emits-others switch
}
static inline bool find_particle_fields(EngineText t, size_t update, size_t *mark) {
  // Stock puts three field reads farther from the update. Keep the short
  // range first: tuned engines have another trigger read beyond it.
  return particle_fields_in_range(t, update, 0x1200, mark) ||
         particle_fields_in_range(t, update, 0x1800, mark);
}

typedef struct {
  size_t cancelled, list_next, release_weak;
} DispatchCode;
static inline bool find_dispatch(EngineText t, DispatchCode *d) {
  static const uint32_t check[] = {0xd100c3ff, 0xf9000bfe, 0xa9024ff4, 0x91034000, 0x910003e8, ANY_CALL,
                                   0xf94007e0, 0xb4000360, ANY_CALL,   0xa94023e9, 0xf100001f, 0xaa0003f3,
                                   0x9a8903f4, 0xb4000068, 0xaa0803e0, ANY_CALL,   0xb4000094, 0x3940e288};
  static const uint32_t next[] = {0xaa0003e8, 0xf9400400, 0xeb08001f, 0x540003a0, 0xf9000d00, 0xf9400009, 0xb40000e9,
                                  0xf940040a, 0xf900052a, 0xf940040a, 0xf9000149, 0xa9007c1f, 0xf9400d00, 0xf9400909,
                                  0xeb09001f, 0x54000260, 0xf940000b, 0xaa0003ea, 0xb40000eb, 0xf940040a, 0xf900056a,
                                  0xf940040a, 0xf900014b, 0xa9007c1f, 0xf9400d0a, 0xf9400128, 0xa9002408, 0xf9000500,
                                  0xf9400408, 0xf9000100, 0xaa0a03e0, 0xd65f03c0, 0xaa1f03e0, 0xf9000d1f, 0xd65f03c0};
  if (scan_code(t, 0, t.words, check, sizeof check / 4, &d->cancelled, 1) != 1)
    return false;
  d->release_weak = call_target(t.code, d->cancelled + 15);
  if (d->release_weak >= t.words)
    return false;
  // Other lists may share the same code. The behaviour loop sits just before the
  // one it calls.
  size_t twins[8], n = scan_code(t, 0, t.words, next, sizeof next / 4, twins, 8), hits = 0;
  for (size_t i = 0; i < n && i < 8; i++)
    for (size_t at = twins[i] > 0x80 ? twins[i] - 0x80 : 0; at < twins[i]; at++)
      if (is_call(t.code[at]) && call_target(t.code, at) == twins[i]) {
        d->list_next = twins[i];
        hits++;
        break;
      }
  return n <= 8 && hits == 1;
}
// The call that sends OnParticleUpdateJobScheduled, shortly after the update.
static inline bool find_particle_message(EngineText t, size_t update, size_t *call) {
  // ldr x1, [x1, #imm] / add x2, sp, #0x28 / mov x0, x24 / bl SendMessage
  static const uint32_t sig[] = {0x9100a3e2, 0xaa1803e0, ANY_CALL};
  size_t at;
  if (scan_code(t, update, update + 0x2000, sig, 3, &at, 1) != 1 || (t.code[at - 1] & 0xffc003ff) != 0xf9400021)
    return false;
  *call = at + 2;
  return true;
}
// At the start of a frame Unity queues a marker for the render thread and waits
// until that thread has reached it. The instruction that passes the marker's number.
static inline bool find_frame_wait(EngineText t, size_t *at) {
  static const uint32_t sig[] = {0xf9400268, 0x2a0003e1, 0xaa1303e0, 0xf9437508,
                                 0xd63f0100, 0xf9400268, 0xaa1303e0, 0xf9456901};
  if (scan_code(t, 0, t.words, sig, sizeof sig / 4, at, 1) != 1)
    return false;
  ++*at;
  return true;
}
// Each GPU buffer keeps a queue of old memory for reuse. The render thread takes
// from it (take) while Unity's submit thread puts memory back (give, reached from
// prune, which cleans up one list). Unity has no lock on the queue. give_base is
// give for a pointer to the second base class.
typedef struct {
  size_t take, give, give_base, destroy, prune;
} BufferCode;
static inline bool find_buffer_queue(EngineText t, BufferCode *b) {
  static const uint32_t take[] = {0xa9be57fe, 0xa9014ff4, 0xf9406008, 0xaa0003f3, 0xb4000248, 0xf9405e68,
                                  0xf9405269, 0xd346fd0a, 0x927dd94a, 0xf86a6929, 0x92402108, 0xf8687934,
                                  0xf9400e69, 0xf9405688, 0xeb09011f, 0x54000082, 0xaa1303e0, ANY_CALL};
  static const uint32_t give[] = {0xf81e0ffe, 0xa9014ff4, 0xf9405c08, 0xaa0003f3, 0xb4000108,
                                  0xf9405e74, 0x39424288, 0x340000a8, 0xf9405668, 0xf9400e89,
                                  0xeb09011f, 0x540000a2, 0xaa1303e0, 0xa9414ff4, 0xf84207fe};
  static const uint32_t give_base[] = {0xf81e0ffe, 0xa9014ff4, 0xf9403c08, 0xd1010013, 0xb4000108,
                                       0xf9405e74, 0x39424288, 0x340000a8, 0xf9405668, 0xf9400e89,
                                       0xeb09011f, 0x540000a2, 0xaa1303e0, 0xa9414ff4, 0xf84207fe};
  static const uint32_t prune[] = {0xd100c3ff, 0xf9000bfe, 0xa9024ff4, 0xaa0103f4, 0xaa0003f3, 0x91006001,
                                   0x910063e0, ANY_CALL,   0xf9400268, 0xf27ff908, 0xf90007e8, 0x540001a0,
                                   0xf94007e8, 0xf94007e0, 0xb4000188, 0x910023e8, 0xf940040a, 0xf9400108};
  // The destructor follows take. Both call the function that empties the queue.
  static const uint32_t destroy[] = {0xa9bf4ffe, 0xaa0003f3, 0xf9402000};
  enum { TAKE_WORDS = 117, TAKE_CLEAR = 17, DESTROY_CLEAR = 15 };
#define ONE(name) (scan_code(t, 0, t.words, name, sizeof name / 4, &b->name, 1) == 1)
  if (!ONE(take) || !ONE(give) || !ONE(give_base) || !ONE(prune))
    return false;
#undef ONE
  b->destroy = b->take + TAKE_WORDS;
  size_t clear = b->destroy + DESTROY_CLEAR;
  return clear < t.words && code_matches(t.code + b->destroy, destroy, 3) && is_call(t.code[clear]) &&
         call_target(t.code, clear) == call_target(t.code, b->take + TAKE_CLEAR);
}
