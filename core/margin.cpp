// Margin Check core - a margin line (a list of points) as a thin STL tube.
//
// Freestanding C++: no libc, no STL, no exceptions. It builds for wasm32
// (the web page) and as a static library (the command line tool).
//
// Input: text with x y z triples, like an exocad -margin.xyz file. The first
// line may hold the number of points. Points may arrive unordered, as a 3Shape
// .pts cloud; then a nearest neighbour walk sorts them.
//
// Output: a closed Catmull-Rom spline through the points, swept with a circular
// profile and written as a binary STL.

typedef unsigned char u8;
typedef unsigned int u32;
typedef int i32;
typedef float f32;

// ---------------------------------------------------------------- memory ----

static const u32 kArenaBytes = 64u << 20;
__attribute__((aligned(16))) static u8 gArena[kArenaBytes];
static u32 gArenaTop = 0;

static void* alloc(u32 bytes) {
  u32 at = (gArenaTop + 15u) & ~15u;
  if (bytes > kArenaBytes || at + bytes > kArenaBytes) return 0;
  gArenaTop = at + bytes;
  void* p = gArena + at;
  u8* b = (u8*)p;
  for (u32 i = 0; i < bytes; i++) b[i] = 0;
  return p;
}

static f32 sqrtf32(f32 x) { return __builtin_sqrtf(x); }
static f32 absf32(f32 x) { return x < 0 ? -x : x; }
static f32 floorf32(f32 x) { return __builtin_floorf(x); }

// ------------------------------------------------------------------ input ---

static f32* gIn = 0;        // points as read, 3 per point
static i32 gInCount = 0;
static i32 gCount = 0;      // points after ordering
static f32* gPts = 0;       // points in order, 3 per point
static i32 gOrdered = 0;    // 1 when the input was unordered and got sorted
static i32 gClosed = 0;     // 1 when the outline closes on itself
static i32 gInputClosed = 0; // 1 when the file repeats the first point
static f32 gLength = 0;     // loop length in file units
static i32 gError = 0;

static bool isSpace(u8 c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// Reads one float. Returns 0 when there is no number at this point.
static i32 readNumber(const u8** pp, const u8* end, f32* out, i32* hasDot) {
  const u8* p = *pp;
  while (p < end && !( (*p >= '0' && *p <= '9') || *p == '-' || *p == '+' || *p == '.')) {
    if (*p == '#') { while (p < end && *p != '\n') p++; continue; }
    p++;
  }
  if (p >= end) { *pp = p; return 0; }
  i32 sign = 1;
  if (*p == '-' || *p == '+') { if (*p == '-') sign = -1; p++; }
  f32 v = 0;
  bool any = false, dotted = false;
  while (p < end && *p >= '0' && *p <= '9') { v = v * 10 + (f32)(*p - '0'); p++; any = true; }
  if (p < end && *p == '.') {
    dotted = true;
    p++;
    f32 f = 0.1f;
    while (p < end && *p >= '0' && *p <= '9') { v += (f32)(*p - '0') * f; f *= 0.1f; p++; any = true; }
  }
  if (any && p < end && (*p == 'e' || *p == 'E')) {
    dotted = true;
    p++;
    i32 es = 1;
    if (p < end && (*p == '-' || *p == '+')) { if (*p == '-') es = -1; p++; }
    i32 ev = 0;
    while (p < end && *p >= '0' && *p <= '9') { ev = ev * 10 + (*p - '0'); p++; }
    if (ev > 64) ev = 64;
    for (i32 i = 0; i < ev; i++) v = es > 0 ? v * 10 : v * 0.1f;
  }
  *pp = p;
  if (!any) return 0;
  *out = sign * v;
  if (hasDot) *hasDot = dotted ? 1 : 0;
  return 1;
}

static f32 dist3(const f32* a, const f32* b) {
  f32 dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
  return sqrtf32(dx * dx + dy * dy + dz * dz);
}

static f32 pathLength(const f32* p, i32 n, i32 closed) {
  f32 sum = 0;
  for (i32 i = 1; i < n; i++) sum += dist3(p + i * 3, p + (i - 1) * 3);
  if (closed && n > 2) sum += dist3(p, p + (n - 1) * 3);
  return sum;
}

// Greedy nearest neighbour walk: turns a point cloud into a path.
static void orderPoints() {
  i32 n = gInCount;
  f32* out = (f32*)alloc((u32)n * 3u * 4u);
  u8* used = (u8*)alloc((u32)n);
  if (!out || !used) return;

  i32 at = 1;
  out[0] = gIn[0]; out[1] = gIn[1]; out[2] = gIn[2];
  used[0] = 1;
  while (at < n) {
    f32 best = 1e30f;
    i32 bestIdx = -1;
    for (i32 i = 0; i < n; i++) {
      if (used[i]) continue;
      f32 d = dist3(out + (at - 1) * 3, gIn + i * 3);
      if (d < best) { best = d; bestIdx = i; }
    }
    if (bestIdx < 0) break;
    used[bestIdx] = 1;
    out[at * 3] = gIn[bestIdx * 3];
    out[at * 3 + 1] = gIn[bestIdx * 3 + 1];
    out[at * 3 + 2] = gIn[bestIdx * 3 + 2];
    at++;
  }
  gPts = out;
  gCount = at;
}

extern "C" {

void mc_reset() {
  gArenaTop = 0;
  gIn = 0;
  gPts = 0;
  gInCount = 0;
  gCount = 0;
  gOrdered = 0;
  gClosed = 0;
  gInputClosed = 0;
  gLength = 0;
  gError = 0;
}

void* mc_alloc(u32 bytes) { return alloc(bytes); }

u32 mc_arena_used() { return gArenaTop; }

// Returns the point count, or a negative error code.
i32 mc_parse(const u8* data, i32 len) {
  if (!data || len < 6) { gError = -1; return -1; }
  f32* nums = (f32*)alloc((u32)len * 4u);
  if (!nums) { gError = -5; return -5; }
  i32 count = 0;
  const u8* p = data;
  const u8* end = data + len;
  f32 v = 0;
  i32 dotted = 0;
  while (readNumber(&p, end, &v, &dotted)) {
    nums[count++] = v;
    if (count >= (i32)len) break; // cannot hold more numbers than bytes
  }
  if (count < 9) { gError = -2; return -2; }

  i32 start = 0;
  // exocad writes an optional first line with the number of points.
  if (count % 3 == 1) {
    f32 first = nums[0];
    if (first >= 3 && first <= (f32)(count / 3) && first == floorf32(first)) start = 1;
  }
  i32 n = (count - start) / 3;
  if (n < 3) { gError = -2; return -2; }
  if (n > 20000) { gError = -4; return -4; }

  f32* pts = (f32*)alloc((u32)n * 3u * 4u);
  if (!pts) { gError = -5; return -5; }
  for (i32 i = 0; i < n * 3; i++) pts[i] = nums[start + i];

  // Some writers repeat the first point at the end. Drop it, so the walk does
  // not stop on a zero length segment, and remember that the file was closed.
  if (n >= 4 && dist3(pts, pts + (n - 1) * 3) <= 1e-4f) {
    gInputClosed = 1;
    n--;
  }

  gIn = pts;
  gInCount = n;

  f32 given = pathLength(pts, n, 0);
  orderPoints();
  if (gCount < 3) { gError = -3; return -3; }
  f32 sorted = pathLength(gPts, gCount, 0);
  if (sorted < given * 0.85f) {
    gOrdered = 1;
  } else {
    // The input was already in order; keep it exactly as it came.
    gPts = pts;
    gCount = n;
  }

  f32 gap = dist3(gPts, gPts + (gCount - 1) * 3);
  f32 loop = pathLength(gPts, gCount, 0);
  f32 tol = loop * 0.05f > 1.0f ? loop * 0.05f : 1.0f;
  gClosed = (gInputClosed || gap <= tol) ? 1 : 0;
  // The walk goes all the way round, so the return segment counts.
  gLength = loop + (gap > 1e-4f ? gap : 0.0f);

  gError = 0;
  return gCount;
}

// ------------------------------------------------------------- the tube ----

static f32* gTube = 0;   // 9 floats per triangle
static i32 gTubeTris = 0;
static i32 gTubeRings = 0;
static f32 gTubeRadius = 0;
static const i32 kRing = 8;
static const f32 kRingCos[8] = {1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f, 0.0f, 0.70710678f};
static const f32 kRingSin[8] = {0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f};

static void catmull(f32 t, const f32* p0, const f32* p1, const f32* p2, const f32* p3, f32* out) {
  f32 t2 = t * t, t3 = t2 * t;
  for (i32 a = 0; a < 3; a++) {
    out[a] = 0.5f * ((2.0f * p1[a]) + (-p0[a] + p2[a]) * t +
                     (2.0f * p0[a] - 5.0f * p1[a] + 4.0f * p2[a] - p3[a]) * t2 +
                     (-p0[a] + 3.0f * p1[a] - 3.0f * p2[a] + p3[a]) * t3);
  }
}

static void normalise(f32* v) {
  f32 l = sqrtf32(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (l > 1e-20f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

static void cross3(const f32* a, const f32* b, f32* out) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

static f32 dot3(const f32* a, const f32* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Builds the tube. Returns 0, or a negative code.
static i32 buildTube(f32 radius) {
  gTube = 0;
  gTubeTris = 0;
  gTubeRings = 0;
  if (gCount < 3 || !gPts) return -1;
  if (radius <= 0) radius = 0.4f;

  i32 n = gCount;
  i32 rings = n * 12;
  if (rings < 240) rings = 240;
  if (rings > 8000) rings = 8000;

  f32* curve = (f32*)alloc((u32)rings * 3u * 4u);
  if (!curve) return -2;
  for (i32 i = 0; i < rings; i++) {
    f32 u = (f32)i * (f32)n / (f32)rings;
    i32 seg = (i32)floorf32(u);
    f32 t = u - (f32)seg;
    i32 i0 = ((seg - 1) % n + n) % n;
    i32 i1 = seg % n;
    i32 i2 = (seg + 1) % n;
    i32 i3 = (seg + 2) % n;
    catmull(t, gPts + i0 * 3, gPts + i1 * 3, gPts + i2 * 3, gPts + i3 * 3, curve + i * 3);
  }

  // Parallel transport: carry the first normal along the curve so the ring
  // does not twist.
  f32* normals = (f32*)alloc((u32)rings * 3u * 4u);
  f32* verts = (f32*)alloc((u32)rings * (u32)kRing * 3u * 4u);
  if (!normals || !verts) return -2;

  f32 tangent[3] = {1, 0, 0};
  f32 nrm[3];
  // A first normal that is not parallel to the first tangent.
  {
    f32 prev[3] = {curve[0] - curve[(rings - 1) * 3], curve[1] - curve[(rings - 1) * 3 + 1], curve[2] - curve[(rings - 1) * 3 + 2]};
    normalise(prev);
    f32 seed[3] = {0, 0, 1};
    if (absf32(prev[2]) > 0.9f) { seed[0] = 1; seed[2] = 0; }
    cross3(prev, seed, nrm);
    normalise(nrm);
    tangent[0] = prev[0]; tangent[1] = prev[1]; tangent[2] = prev[2];
  }

  for (i32 i = 0; i < rings; i++) {
    i32 a = (i - 1 + rings) % rings;
    i32 b = (i + 1) % rings;
    f32 t[3] = {
      curve[b * 3] - curve[a * 3],
      curve[b * 3 + 1] - curve[a * 3 + 1],
      curve[b * 3 + 2] - curve[a * 3 + 2]
    };
    normalise(t);
    // Remove the part of the old normal that points along the new tangent.
    f32 d = dot3(nrm, t);
    nrm[0] -= t[0] * d;
    nrm[1] -= t[1] * d;
    nrm[2] -= t[2] * d;
    normalise(nrm);
    normals[i * 3] = nrm[0];
    normals[i * 3 + 1] = nrm[1];
    normals[i * 3 + 2] = nrm[2];
  }

  for (i32 i = 0; i < rings; i++) {
    const f32* c = curve + i * 3;
    const f32* nn = normals + i * 3;
    f32 bb[3];
    // b = t x n
    i32 q = (i + 1) % rings;
    f32 t[3] = {curve[q * 3] - curve[i * 3], curve[q * 3 + 1] - curve[i * 3 + 1], curve[q * 3 + 2] - curve[i * 3 + 2]};
    normalise(t);
    cross3(t, nn, bb);
    normalise(bb);
    for (i32 j = 0; j < kRing; j++) {
      // Exact values for the eight ring angles: no cos, no sin, no libm.
      f32 ca = kRingCos[j], sa = kRingSin[j];
      f32* v = verts + ((u32)i * (u32)kRing + (u32)j) * 3u;
      v[0] = c[0] + (nn[0] * ca + bb[0] * sa) * radius;
      v[1] = c[1] + (nn[1] * ca + bb[1] * sa) * radius;
      v[2] = c[2] + (nn[2] * ca + bb[2] * sa) * radius;
    }
  }

  i32 tris = rings * kRing * 2;
  f32* out = (f32*)alloc((u32)tris * 9u * 4u);
  if (!out) return -3;
  i32 at = 0;
  for (i32 i = 0; i < rings; i++) {
    i32 i2 = (i + 1) % rings;
    for (i32 j = 0; j < kRing; j++) {
      i32 j2 = (j + 1) % kRing;
      const f32* a = verts + ((u32)i * (u32)kRing + (u32)j) * 3u;
      const f32* b = verts + ((u32)i * (u32)kRing + (u32)j2) * 3u;
      const f32* c = verts + ((u32)i2 * (u32)kRing + (u32)j) * 3u;
      const f32* d = verts + ((u32)i2 * (u32)kRing + (u32)j2) * 3u;
      // Two triangles, wound so the normal points away from the curve.
      for (i32 v = 0; v < 3; v++) out[at * 9 + v] = a[v];
      for (i32 v = 0; v < 3; v++) out[at * 9 + 3 + v] = d[v];
      for (i32 v = 0; v < 3; v++) out[at * 9 + 6 + v] = c[v];
      at++;
      for (i32 v = 0; v < 3; v++) out[at * 9 + v] = a[v];
      for (i32 v = 0; v < 3; v++) out[at * 9 + 3 + v] = b[v];
      for (i32 v = 0; v < 3; v++) out[at * 9 + 6 + v] = d[v];
      at++;
    }
  }

  gTube = out;
  gTubeTris = tris;
  gTubeRings = rings;
  gTubeRadius = radius;
  return 0;
}

static void putU32(u8* p, u32 v) {
  p[0] = (u8)(v & 255);
  p[1] = (u8)((v >> 8) & 255);
  p[2] = (u8)((v >> 16) & 255);
  p[3] = (u8)((v >> 24) & 255);
}

static void putF32(u8* p, f32 v) {
  union { u32 u; f32 f; } c;
  c.f = v;
  putU32(p, c.u);
}

i32 mc_build(f32 radius) { return buildTube(radius); }

i32 mc_tube_triangles() { return gTubeTris; }
const f32* mc_tube_positions() { return gTube; }

i32 mc_error() { return gError; }
i32 mc_point_count() { return gCount; }
i32 mc_ordered() { return gOrdered; }
i32 mc_closed() { return gClosed; }
f32 mc_length() { return gLength; }
const f32* mc_points() { return gPts; }

// 8 floats: points, length, ordered, closed, tube triangles, dims x, y, z.
void mc_summary(f32* out) {
  f32 mn[3] = {1e30f, 1e30f, 1e30f};
  f32 mx[3] = {-1e30f, -1e30f, -1e30f};
  for (i32 i = 0; i < gCount; i++) {
    for (i32 a = 0; a < 3; a++) {
      f32 v = gPts[i * 3 + a];
      if (v < mn[a]) mn[a] = v;
      if (v > mx[a]) mx[a] = v;
    }
  }
  out[0] = (f32)gCount;
  out[1] = gLength;
  out[2] = (f32)gOrdered;
  out[3] = (f32)gClosed;
  out[4] = (f32)gTubeTris;
  out[5] = gCount > 0 ? mx[0] - mn[0] : 0;
  out[6] = gCount > 0 ? mx[1] - mn[1] : 0;
  out[7] = gCount > 0 ? mx[2] - mn[2] : 0;
}

// Binary STL of the tube. Returns the buffer and writes its length.
const u8* mc_export_stl(f32 radius, i32* outLen) {
  if (outLen) *outLen = 0;
  if (radius <= 0) radius = gTubeRadius > 0 ? gTubeRadius : 0.4f;
  if (!gTube || absf32(radius - gTubeRadius) > 1e-6f) {
    if (buildTube(radius) != 0) return 0;
  }
  if (!gTube || gTubeTris <= 0) return 0;

  u32 len = 84u + (u32)gTubeTris * 50u;
  if (len > kArenaBytes / 2) return 0;
  u8* out = (u8*)alloc(len);
  if (!out) return 0;

  const char* name = "Margin Check tube, millimetres";
  for (i32 i = 0; name[i] && i < 80; i++) out[i] = (u8)name[i];
  putU32(out + 80, (u32)gTubeTris);

  u8* p = out + 84;
  for (i32 t = 0; t < gTubeTris; t++) {
    const f32* s = gTube + t * 9;
    f32 ux = s[3] - s[0], uy = s[4] - s[1], uz = s[5] - s[2];
    f32 vx = s[6] - s[0], vy = s[7] - s[1], vz = s[8] - s[2];
    f32 nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    f32 l = sqrtf32(nx * nx + ny * ny + nz * nz);
    if (l > 0) { nx /= l; ny /= l; nz /= l; } else { nx = ny = nz = 0; }
    putF32(p, nx); putF32(p + 4, ny); putF32(p + 8, nz);
    putF32(p + 12, s[0]); putF32(p + 16, s[1]); putF32(p + 20, s[2]);
    putF32(p + 24, s[3]); putF32(p + 28, s[4]); putF32(p + 32, s[5]);
    putF32(p + 36, s[6]); putF32(p + 40, s[7]); putF32(p + 44, s[8]);
    p[48] = 0; p[49] = 0;
    p += 50;
  }
  if (outLen) *outLen = (i32)len;
  return out;
}

} // extern "C"
