#include <stddef.h>
#include <assert.h>
#include "stock_quads.h"

int main(void) {
  static int indices[6 * ORB_LIMIT];
  static Vec pos[4 * ORB_LIMIT], normals[4 * ORB_LIMIT];
  static OrbUV uv[4 * ORB_LIMIT];
  static uint32_t colors[4 * ORB_LIMIT];
  OrbStream out = {pos, normals, uv, colors};
  Vec right = {1, 0, 0}, up = {0, 1, 0}, forward = {0, 0, 1};
  static Orb orbs[ORB_LIMIT];
  orb_indices(indices);
  for (int i = 0; i < ORB_LIMIT * 6; i++)
    assert(indices[i] / 4 == i / 6);
  orb_write(out, NULL, 0, right, up, forward);
  orbs[0] = (Orb){{2, 1, 3}, .5f, 3, .5f, 42};
  orbs[1] = (Orb){{0, 0, 5}, 1, 5, .25f, 99};
  orb_write(out, orbs, 2, right, up, forward);
  assert(colors[0] == 99 && colors[4] == 42);
  assert(pos[0].x == -1 && pos[0].y == -1 && pos[0].z == 5);
  assert(pos[2].x == 1 && pos[2].y == 1 && normals[2].z == -1);
  assert(uv[0].u == 3.f / 32 && uv[2].v == 4.f / 16 && uv[4].u == 0);
  assert(pos[4].x == 1.5f && pos[4].y == .5f);
  for (int i = 8; i < ORB_LIMIT * 4; ++i)
    assert(pos[i].x == 2 && pos[i].y == 1 && pos[i].z == 3);
  for (int i = 0; i < ORB_LIMIT; i++)
    orbs[i] = (Orb){{0, 0, i}, .5f, i, 0, i};
  orb_write(out, orbs, ORB_LIMIT, right, up, forward);
  for (int i = 0; i < ORB_LIMIT; i++)
    assert(colors[i * 4] == (unsigned)(ORB_LIMIT - i - 1));
  return 0;
}
