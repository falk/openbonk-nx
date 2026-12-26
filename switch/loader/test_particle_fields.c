// Synthetic field reads exercise the two known layouts without a private APK.
#include "engine_scan.h"
#include <assert.h>
#include <string.h>

static uint32_t code[0x1900];
static void layout(size_t fields) {
  memset(code, 0, sizeof code);
  static const uint32_t child[] = {0xf9401f08, 0xaa1703e1, 0x3900811f};
  static const uint32_t marking[] = {0xaa1403f7, 0xf84086a0, ANY_CALL, 0xf10006f7, 0x54ffffa1};
  static const uint32_t children[] = {0x52824509, 0xf81f83a8, 0xf9402008, 0x38696909};
  static const uint32_t trigger[] = {0xf9402308, 0x52823c09, 0x38696909};
  static const uint32_t collision[] = {0x397f2109, 0x34fffe49, 0xb94fcd08, 0x7100051f};
  memcpy(code + 0x5e, child, sizeof child);
  memcpy(code + 0x6a, marking, sizeof marking);
  code[0x6c] |= fields - 4 - 0x6c;
  memcpy(code + fields, children, sizeof children);
  memcpy(code + fields + 0x9c, trigger, sizeof trigger);
  memcpy(code + fields + 0xc2, collision, sizeof collision);
}
int main(void) {
  EngineText t = {code, sizeof code / sizeof *code};
  size_t mark;
  layout(0x10c6);
  memcpy(code + 0x1600, code + 0x1162, 3 * sizeof *code);
  assert(find_particle_fields(t, 0, &mark) && mark == 0x10c2);
  layout(0x170c);
  assert(find_particle_fields(t, 0, &mark) && mark == 0x1708);
  assert(!find_particle_fields((EngineText){code, 0x17d1}, 0, &mark));
  memcpy(code + 0x1600, code + 0x17a8, 3 * sizeof *code);
  assert(!find_particle_fields(t, 0, &mark)); // ambiguous trigger
  layout(0x170c);
  code[0x6c] -= 16;
  assert(!find_particle_fields(t, 0, &mark)); // wrong marking target
  layout(0x170c);
  code[0x17ce] = 0;
  assert(!find_particle_fields(t, 0, &mark)); // missing collision switch
  return 0;
}
