// Engine-independent parts of dispatch.c, shared with test_dispatch.c.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// libc++ control block. Both counts are stored minus one.
typedef struct Control {
  void (**vtable)(struct Control *);
  int64_t strong, weak;
} Control;
static void (*release_weak)(Control *);

// MonoBehaviour holds a weak_ptr at +0xe0. Unity copies it, locks the copy and
// drops both. The member itself keeps the block alive, so lock it directly.
static bool cancelled(const char *behaviour) {
  const char *state;
  Control *c;
  memcpy(&state, behaviour + 0xe0, sizeof state);
  memcpy(&c, behaviour + 0xe8, sizeof c);
  if (!c)
    return false;
  int64_t n = __atomic_load_n(&c->strong, __ATOMIC_ACQUIRE);
  do {
    if (n == -1)
      return false;
  } while (!__atomic_compare_exchange_n(&c->strong, &n, n + 1, true, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
  bool flag = state && state[0x38];
  if (__atomic_fetch_sub(&c->strong, 1, __ATOMIC_ACQ_REL) == 0) {
    c->vtable[2](c); // __on_zero_shared
    release_weak(c);
  }
  return flag;
}

typedef struct Node {
  struct Node *prev, *next;
  char *object;
} Node;
typedef struct {
  Node pending; // sentinel for nodes still to visit; object is the home list
  Node *current;
} Iterator;
_Static_assert(offsetof(Iterator, current) == 0x18, "iterator layout");
static bool prefetching = true;

static void unlink_node(Node *n) {
  if (n->prev) {
    n->prev->next = n->next;
    n->next->prev = n->prev;
    n->prev = n->next = NULL;
  }
}
// Move the next node back to its list and return it, as Unity's safe iterator
// does. Then start loading the node after it while this script runs.
static Node *list_next(Iterator *it) {
  Node *n = it->pending.next, *home = (Node *)it->pending.object;
  if (n == &it->pending) {
    it->current = NULL;
    return NULL;
  }
  it->current = n;
  unlink_node(n);
  if (n != home) {
    n->prev = home->prev;
    n->next = home;
    n->prev->next = n;
    home->prev = n;
  }
  Node *after = it->pending.next;
  if (prefetching && after != &it->pending) {
    const char *object = after->object;
    __builtin_prefetch(object);
    __builtin_prefetch(object + 0xe0);
    __builtin_prefetch(object + 0x120);
    __builtin_prefetch(after->next);
  }
  return n;
}
