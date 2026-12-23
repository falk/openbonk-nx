// Check that every hooked engine function is found in the given libunity.so files.
// cc -O2 test_engine_scan.c -o /tmp/scan && /tmp/scan LIBUNITY.so...
#include "engine_scan.h"
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
int main(int argc, char **argv) {
  int bad = argc < 2;
  for (int a = 1; a < argc; a++) {
    FILE *f = fopen(argv[a], "rb");
    if (!f)
      return perror(argv[a]), 2;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *d = malloc(n);
    if (fread(d, 1, n, f) != (size_t)n)
      return 2;
    fclose(f);
    const Elf64_Ehdr *e = (void *)d;
    const Elf64_Phdr *p = (void *)(d + e->e_phoff);
    while (!(p->p_type == PT_LOAD && p->p_flags & PF_X))
      p++;
    EngineText t = {(const uint32_t *)(d + p->p_offset), p->p_filesz / 4};
    DispatchCode c = {0};
    size_t update = 0, call = 0, wait = 0;
    clock_t begin = clock();
    bool ok1 = find_dispatch(t, &c), ok2 = find_particle_update(t, &update),
         ok3 = ok2 && find_particle_message(t, update, &call), ok4 = find_frame_wait(t, &wait);
    BufferCode b = {0};
    size_t mark = 0;
    bool ok6 = ok2 && find_particle_fields(t, update, &mark);
    bool ok5 = find_buffer_queue(t, &b);
    double ms = 1e3 * (clock() - begin) / CLOCKS_PER_SEC;
#define AT(i) (unsigned long)(p->p_vaddr + 4 * (i))
    printf("%s dispatch=%d particles=%d message=%d wait=%d cancelled=%lx list_next=%lx release_weak=%lx update=%lx call=%lx "
           "wait=%lx %.1f ms\n",
           argv[a], ok1, ok2, ok3, ok4, AT(c.cancelled), AT(c.list_next), AT(c.release_weak), AT(update), AT(call), AT(wait), ms);
    printf("  fields=%d mark=%lx buffers=%d take=%lx give=%lx give_base=%lx destroy=%lx prune=%lx\n", ok6, AT(mark), ok5, AT(b.take), AT(b.give),
           AT(b.give_base), AT(b.destroy), AT(b.prune));
    bad |= !(ok1 && ok2 && ok3 && ok4 && ok5 && ok6);
    free(d);
  }
  return bad;
}
