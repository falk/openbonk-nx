// Single-threaded Linux stand-ins for the libnx calls in apkfile.c and fs_cache.c.
#pragma once
#include <stdarg.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t s64;
typedef int Result, Mutex, FsFileSystem;
typedef struct { u32 session, object_id; } Service;
typedef struct { Service s; } FsFile;
enum { FS_MAX_PATH = 4096, FsOpenMode_Read = 1, FsReadOption_None = 0 };

#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)
static inline void mutexInit(Mutex *m) { (void)m; }
static inline void mutexLock(Mutex *m) { (void)m; }
static inline void mutexUnlock(Mutex *m) { (void)m; }
static inline u64 armGetSystemTick(void) { return 0; }
static inline u64 armTicksToNs(u64 ticks) { return ticks; }
static inline int serviceIsActive(Service *s) { return s->session != 0; }

FsFileSystem *fsdevGetDeviceFileSystem(const char *name);
Result fsFsOpenFile(FsFileSystem *fs, const char *path, u32 mode, FsFile *out);
Result fsFileGetSize(FsFile *f, s64 *size);
Result fsFileRead(FsFile *f, s64 off, void *buf, u64 size, u32 option, u64 *out);
void fsFileClose(FsFile *f);
