// Compare list_next with a direct transcription of Unity's machine code.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dispatch_core.h"
static int zeroed;
static void count_zero(Control *c) {
  (void)c;
  zeroed++;
}
static void (*table[5])(Control *) = {count_zero, count_zero, count_zero, count_zero, count_zero};
static Node *unity_next(Iterator *x8) {
  Node *x0 = x8->pending.next;
  if (x0 == &x8->pending) { x8->current = NULL; return NULL; }
  x8->current = x0;
  Node *x9 = x0->prev;
  if (x9) { x9->next = x0->next; x0->next->prev = x9; x0->prev = x0->next = NULL; x0 = x8->current; }
  x9 = (Node *)x8->pending.object;
  if (x0 == x9) return x0;
  Node *x11 = x0->prev, *x10 = x0;
  if (x11) { x11->next = x0->next; x0->next->prev = x11; x0->prev = x0->next = NULL; x10 = x8->current; }
  Node *p = x9->prev; x0->prev = p; x0->next = x9; p->next = x0; x0->next->prev = x0;
  return x10;
}
static int run(Node *(*next)(Iterator *), unsigned seed, int *out) {
  enum { N = 40 };
  static Node home, nodes[N];
  static char objects[N][0x140];
  Iterator it = {0};
  srand(seed);
  int count = rand() % (N + 1), used = 0;
  it.pending.prev = it.pending.next = &it.pending;
  home.prev = home.next = &home;
  for (int i = 0; i < count; i++) {
    nodes[i] = (Node){it.pending.prev, &it.pending, objects[i]};
    it.pending.prev->next = &nodes[i]; it.pending.prev = &nodes[i];
  }
  it.pending.object = (char *)&home;
  for (Node *n; (n = next(&it));) {
    assert(it.current == n);
    out[used++] = n - nodes;
    if (rand() % 4 == 0) unlink_node(n);                    // script disables itself
    int k = count ? rand() % count : 0;
    if (count && rand() % 5 == 0 && nodes[k].prev) unlink_node(&nodes[k]); // or another
  }
  assert(!it.current);
  out[used++] = -1;
  for (Node *n = home.next; n != &home; n = n->next) { assert(n->next->prev == n); out[used++] = n - nodes; }
  return used;
}
int main(void) {
  int a[100], b[100];
  for (unsigned s = 0; s < 20000; s++) {
    int n = run(unity_next, s, a), m = run(list_next, s, b);
    assert(n == m && !memcmp(a, b, n * sizeof *a));
  }
  // cancelled(): empty, expired, live and last-owner states.
  static char obj[0x140], state[0x40];
  Control c = {table, 3, 0};
  char *sp = state; Control *cp = NULL;
  memcpy(obj + 0xe0, &sp, 8); state[0x38] = 1;
  assert(!cancelled(obj));
  cp = &c; memcpy(obj + 0xe8, &cp, 8);
  assert(cancelled(obj) && c.strong == 3 && !zeroed);
  state[0x38] = 0; assert(!cancelled(obj) && c.strong == 3);
  state[0x38] = 1; c.strong = -1; assert(!cancelled(obj) && c.strong == -1 && !zeroed);
  puts("dispatch ok");
}
