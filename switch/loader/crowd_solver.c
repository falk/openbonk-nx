#include "crowd_solver.h"
#if defined(__aarch64__) && !defined(CROWD_SCALAR)
#include <arm_neon.h>
#endif

static inline float len2(Vec v) { return v.x * v.x + v.y * v.y + v.z * v.z; }
static inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec sub(Vec a, Vec b) { return (Vec){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vec scale(Vec v, float k) { return (Vec){v.x * k, v.y * k, v.z * k}; }
static inline float absf(float f) { return __builtin_fabsf(f); }
static inline float positive(float f) { return f > 0 ? f : 0; }

// Reject separated capsules in groups of four. Inflate each by its own
// travel distance this tick to admit approaching pairs before integration.
static inline unsigned candidates(const CrowdScratch *s, int i, int j) {
#if defined(__aarch64__) && !defined(CROWD_SCALAR)
#define DELTA(field) vsubq_f32(vld1q_f32(s->field + j), vdupq_n_f32(s->field[i]))
#define SUM(field) vaddq_f32(vld1q_f32(s->field + j), vdupq_n_f32(s->field[i]))
  float32x4_t x = DELTA(x), z = DELTA(z), r = SUM(reach);
  float32x4_t y = vmaxq_f32(vdupq_n_f32(0), vsubq_f32(vabsq_f32(DELTA(y)), SUM(half)));
  float32x4_t d = vaddq_f32(vaddq_f32(vmulq_f32(x, x), vmulq_f32(y, y)), vmulq_f32(z, z));
  uint32x4_t lanes = {1, 2, 4, 8};
  return vaddvq_u32(vandq_u32(vcleq_f32(d, vmulq_f32(r, r)), lanes));
#undef DELTA
#undef SUM
#else
  unsigned mask = 0;
  for (int k = 0; k < 4; k++) {
    float dx = s->x[j + k] - s->x[i], dz = s->z[j + k] - s->z[i];
    float dy = positive(absf(s->y[j + k] - s->y[i]) - (s->half[i] + s->half[j + k]));
    float r = s->reach[i] + s->reach[j + k];
    if (dx * dx + dy * dy + dz * dz <= r * r)
      mask |= 1u << k;
  }
  return mask;
#endif
}
// Apply one contact. motion holds {vx, vy, vz, inverse mass}. The vector form
// keeps the scalar evaluation order, so both give the same bits.
static inline void project(Contact *c, float (*motion)[4]) {
  float *a = motion[c->a], *z = motion[c->b];
#if defined(__aarch64__) && !defined(CROWD_SCALAR)
  float32x4_t va = vld1q_f32(a), vz = vld1q_f32(z);
  // The fourth lane reads target. It never reaches the sum or the velocities.
  float32x4_t n = vld1q_f32(&c->normal.x);
  float32x4_t m = vmulq_f32(vsubq_f32(vz, va), n);
  float32x2_t xy = vget_low_f32(m);
  float speed = vget_lane_f32(vpadd_f32(xy, xy), 0) + vgetq_lane_f32(m, 2);
#else
  Vec n = c->normal;
  float speed = (z[0] - a[0]) * n.x + (z[1] - a[1]) * n.y + (z[2] - a[2]) * n.z;
#endif
  float closing = c->target - speed;
  if (closing <= 0 && c->impulse == 0)
    return;
  float next = positive(c->impulse + closing * c->effective_mass);
  float change = next - c->impulse;
  c->impulse = next;
#if defined(__aarch64__) && !defined(CROWD_SCALAR)
  // Clear the fourth lane to keep each inverse mass.
  n = vsetq_lane_f32(0, n, 3);
  vst1q_f32(a, vsubq_f32(va, vmulq_n_f32(n, change * vgetq_lane_f32(va, 3))));
  vst1q_f32(z, vsubq_f32(vz, vmulq_n_f32(n, -change * vgetq_lane_f32(vz, 3))));
#else
  float ka = change * a[3], kz = -change * z[3];
  a[0] -= n.x * ka, a[1] -= n.y * ka, a[2] -= n.z * ka;
  z[0] -= n.x * kz, z[1] -= n.y * kz, z[2] -= n.z * kz;
#endif
}
_Static_assert(__builtin_offsetof(Contact, target) == 12, "normal and target load together");
bool crowd_step(CrowdScratch *s, Body *b, int n, float dt) {
  if (n < 0 || n > CROWD_MAX || !(dt > 0 && dt <= 0.1f))
    return false;
  s->pairs = 0;
  s->tested = 0;
  s->count = 0;
  float reach_tmp[CROWD_MAX];
  float minx_tmp[CROWD_MAX];
  for (int i = 0; i < n; i++) {
    Body a = b[i];
    if (!(a.radius > 0 && a.radius < 100 && a.half >= 0 && a.half < 100 && a.inv_mass >= 0 &&
          a.inv_mass < 1e6f && len2(a.v) < 1e8f && len2(a.p) < 1e14f))
      return false;
    s->saved[i] = a.v;
    s->motion[i][0] = a.v.x;
    s->motion[i][1] = a.v.y;
    s->motion[i][2] = a.v.z;
    s->motion[i][3] = a.inv_mass;
    float r = a.radius + dt * __builtin_sqrtf(len2(a.v)) + 0.01f;
    reach_tmp[i] = r;
    minx_tmp[i] = a.p.x - r;
    s->order[i] = (uint16_t)i;
  }
  // 1D X-axis sweep-and-prune: insertion sort order[] by min_x (stable, O(N) when nearly sorted).
  for (int i = 1; i < n; i++) {
    uint16_t key_idx = s->order[i];
    float key_x = minx_tmp[key_idx];
    int j = i - 1;
#if defined(__aarch64__) && !defined(CROWD_SCALAR)
    // The prefix is sorted. If the first of eight indices must move,
    // shift all eight at once. Strict comparison preserves equal-key order.
    while (j >= 7 && minx_tmp[s->order[j - 7]] > key_x) {
      uint16x8_t block = vld1q_u16(s->order + j - 7);
      vst1q_u16(s->order + j - 6, block);
      j -= 8;
    }
#endif
    while (j >= 0 && minx_tmp[s->order[j]] > key_x) {
      s->order[j + 1] = s->order[j];
      j--;
    }
    s->order[j + 1] = key_idx;
  }
  for (int si = 0; si < n; si++) {
    int idx = s->order[si];
    Body a = b[idx];
    float r = reach_tmp[idx];
    s->x[si] = a.p.x;
    s->y[si] = a.p.y;
    s->z[si] = a.p.z;
    s->half[si] = a.half;
    s->rad[si] = a.radius;
    s->reach[si] = r;
    s->min_x[si] = minx_tmp[idx];
    s->max_x[si] = a.p.x + r;
  }
  for (int si = n; si < n + 4; si++) {
    s->x[si] = s->y[si] = s->z[si] = s->half[si] = s->rad[si] = s->reach[si] = 0;
    s->min_x[si] = 1e30f;
    s->max_x[si] = -1e30f;
    s->order[si] = 0;
  }
  for (int si = 0; si < n; si++) {
    float limit = s->max_x[si];
    int i = s->order[si];
    for (int sj = si + 1; sj < n && s->min_x[sj] <= limit; sj += 4) {
      s->tested += 4;
      unsigned mask = candidates(s, si, sj);
      while (mask) {
        int sk = sj + __builtin_ctz(mask);
        mask &= mask - 1;
        if (sk >= n)
          break;
        int k = s->order[sk];
        const Body a = b[i], c = b[k];
        const float *va = s->motion[i], *vc = s->motion[k];
        if (a.inv_mass + c.inv_mass == 0)
          continue;
        Vec d = sub(c.p, a.p);
        float gap = positive(absf(d.y) - (a.half + c.half));
        d.y = d.y < 0 ? -gap : gap;
        float dist = __builtin_sqrtf(len2(d));
        // Resolve a coincident axis in a deterministic horizontal direction.
        Vec normal = dist > 1e-6f ? scale(d, 1.f / dist) : ((i + k) & 1 ? (Vec){1, 0, 0} : (Vec){0, 0, 1});
        float overlap = a.radius + c.radius - dist;
        float target = overlap > 0 ? 0.25f * positive(overlap - 0.001f) / dt : overlap / dt;
        if (target > 10)
          target = 10;
        // Keep resting contacts, but discard speculative pairs whose current
        // relative normal speed cannot close the gap in this tick.
        if (overlap < -.02f && dot((Vec){vc[0] - va[0], vc[1] - va[1], vc[2] - va[2]}, normal) >= target)
          continue;
        // The caller's bodies are untouched until every pass succeeds.
        if (s->pairs == CONTACT_MAX)
          return false;
        s->contacts[s->pairs++] = (Contact){normal, target, 0, 1.f / (a.inv_mass + c.inv_mass), (uint16_t)i, (uint16_t)k};
        // Apply pass one as contacts arrive. An earlier impact often stops
        // a pursuer before it can reach the bodies behind its neighbour.
        // Keep the original swept bounds and always retain resting contacts.
        project(&s->contacts[s->pairs - 1], s->motion);
      }
    }
  }
  // Project relative normal velocities. The accumulated impulse is clamped
  // to avoid pulling separating bodies together. Leave tangential motion free.
  const int pairs = s->pairs;
  for (int pass = 1; pass < 4; pass++)
    for (int i = 0; i < pairs; i++)
      project(&s->contacts[i], s->motion);
  for (int i = 0; i < n; i++)
    b[i].v = (Vec){s->motion[i][0], s->motion[i][1], s->motion[i][2]};
  s->count = n;
  return true;
}

int crowd_sphere_query(const CrowdScratch *s, int n, float cx, float cy, float cz, float radius,
                       int *out_idx, int max_out) {
  if (n <= 0 || n > CROWD_MAX || radius < 0 || !out_idx || max_out <= 0)
    return 0;
  float x_hi = cx + radius;
  int found = 0;
#if defined(__aarch64__) && !defined(CROWD_SCALAR)
  float32x4_t vcx = vdupq_n_f32(cx), vcy = vdupq_n_f32(cy), vcz = vdupq_n_f32(cz);
  float32x4_t vrad = vdupq_n_f32(radius), vzero = vdupq_n_f32(0);
  uint32x4_t lanes = {1, 2, 4, 8};
  for (int sj = 0; sj < n && s->min_x[sj] <= x_hi; sj += 4) {
    float32x4_t dx = vsubq_f32(vld1q_f32(s->x + sj), vcx);
    float32x4_t dz = vsubq_f32(vld1q_f32(s->z + sj), vcz);
    float32x4_t dy = vmaxq_f32(vzero, vsubq_f32(vabsq_f32(vsubq_f32(vld1q_f32(s->y + sj), vcy)),
                                                vld1q_f32(s->half + sj)));
    float32x4_t r = vaddq_f32(vld1q_f32(s->rad + sj), vrad);
    float32x4_t d2 = vaddq_f32(vaddq_f32(vmulq_f32(dx, dx), vmulq_f32(dy, dy)), vmulq_f32(dz, dz));
    unsigned mask = vaddvq_u32(vandq_u32(vcleq_f32(d2, vmulq_f32(r, r)), lanes));
    while (mask) {
      int sk = sj + __builtin_ctz(mask);
      mask &= mask - 1;
      if (sk >= n)
        break;
      out_idx[found++] = s->order[sk];
      if (found == max_out)
        return found;
    }
  }
#else
  for (int sj = 0; sj < n && s->min_x[sj] <= x_hi; sj++) {
    float dx = s->x[sj] - cx, dz = s->z[sj] - cz;
    float dy = positive(absf(s->y[sj] - cy) - s->half[sj]);
    float r = s->rad[sj] + radius;
    if (dx * dx + dy * dy + dz * dz <= r * r) {
      out_idx[found++] = s->order[sj];
      if (found == max_out)
        return found;
    }
  }
#endif
  return found;
}
