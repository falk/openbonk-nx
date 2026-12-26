// Run the actual patched loader setup and both read caches against a host ZIP.
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>

#include "apk.h"
#include "apkfile.h"
#include "log.h"
#include "paths.h"
#include "setup_ui.h"

const char *path_base(void) { return "."; }
const char *path_internal(void) { return "internal"; }
const char *path_lib(void) { return "internal/lib"; }
void paths_set_apk(const char *path) {}
void log_printf(const char *fmt, ...) {}
void setup_ui_progress(const char *note, const char *what, int permille) {}
int setup_ui_message(const char *title, const char *body) { return 0; }

static u64 bytes_read;
FsFileSystem *fsdevGetDeviceFileSystem(const char *name) {
  static FsFileSystem fs;
  return &fs;
}
Result fsFsOpenFile(FsFileSystem *fs, const char *path, u32 mode, FsFile *out) {
  int fd = open(path, O_RDONLY);
  if (fd < 0)
    return -1;
  out->s = (Service){1, fd};
  return 0;
}
Result fsFileGetSize(FsFile *f, s64 *size) {
  struct stat st;
  if (fstat(f->s.object_id, &st))
    return -1;
  *size = st.st_size;
  return 0;
}
Result fsFileRead(FsFile *f, s64 off, void *buf, u64 size, u32 option, u64 *out) {
  ssize_t got = pread(f->s.object_id, buf, size, off);
  if (got < 0)
    return -1;
  *out = got;
  bytes_read += got;
  return 0;
}
void fsFileClose(FsFile *f) { close(f->s.object_id); }

void fs_cache_stats(u64 *, u64 *, u64 *, unsigned *);
int main(void) {
  GameInfo info;
  int result = apk_setup(&info);
  u64 hits, reads, direct;
  unsigned blocks;
  fs_cache_stats(&hits, &reads, &direct, &blocks);
  printf("%d %d %lu %lu\n", result, info.extracted, (unsigned long)reads, (unsigned long)bytes_read);
  apkfile_close();
  return 0;
}
