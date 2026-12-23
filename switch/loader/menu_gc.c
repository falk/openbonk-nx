// Collect C# garbage as a menu opens, when a pause goes unnoticed, so that the
// heap rarely fills up in the middle of a fight. The collector still runs by
// itself when it has to.
#include "config.h"
#include "so_util.h"
#include <stdint.h>
#include <stdio.h>
#include <switch.h>
#ifdef SD_LOG
#include <netinet/in.h>
#endif
extern so_module *g_il2cpp;

// On UnityMain between player loops.
void ob_menu_gc(int playing) {
  static int was_playing;
  static int64_t after_last;
  static void (*collect)(int);
  static int64_t (*used)(void);
  int opened = was_playing && !playing;
  was_playing = playing;
  if (!opened || !g_il2cpp)
    return;
  if (!collect) {
    collect = (void *)so_sym(g_il2cpp, "il2cpp_gc_collect");
    used = (void *)so_sym(g_il2cpp, "il2cpp_gc_get_used_size");
  }
  if (!collect || !used)
    return;
  // Worth it once a quarter of the headroom has gone since the last time.
  int64_t now = used();
  if (now - after_last < config.gc_headroom_mb * 1048576ll / 4)
    return;
  u64 begin = armGetSystemTick();
  collect(2);
  after_last = used();
#ifdef SD_LOG
  if (__nxlink_host.s_addr)
    printf("[pause] menu collection ms=%.1f used_mb=%.1f->%.1f\n", armTicksToNs(armGetSystemTick() - begin) / 1e6,
           now / 1048576.0, after_last / 1048576.0);
#endif
  (void)begin;
}
