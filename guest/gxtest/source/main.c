// Draws scenes with deterministic random GPU state and prints a checksum of every image, so two
// emulators can be compared line by line. Commands go to the FIFO raw; libogc only sets it up.
#include <gccore.h>
#include <malloc.h>
#include <string.h>

#define EXI ((vu32 *)0xCC006800)
static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static char *hex(char *b, u32 v, int n) { while (n--) *b++ = "0123456789abcdef"[(v >> (n * 4)) & 15]; return b; }
static void report(char k, u32 scene, u32 v) {
  char b[32]; memcpy(b, "BENCH ", 6); b[6] = k; char *p = hex(b + 7, scene, 3); *p++ = ' '; p = hex(p, v, 8); *p = 0; uart(b);
}

static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 below(u32 n) { return (rnd() >> 8) % n; }
static float frnd(float lo, float hi) { return lo + (hi - lo) * (float)(rnd() >> 12) * (1.0f / 1048576.0f); }

static u32 tab[256];
static u32 crc(const void *p, u32 n) { const u8 *b = p; u32 c = ~0u; while (n--) c = tab[(c ^ *b++) & 255] ^ (c >> 8); return ~c; }

#define W8 (*(vu8 *)0xCC008000)
#define W16 (*(vu16 *)0xCC008000)
#define W32 (*(vu32 *)0xCC008000)
#define WF (*(vf32 *)0xCC008000)
static void bp(u32 r, u32 v) { W8 = 0x61; W32 = r << 24 | (v & 0xFFFFFF); }
static void cp(u32 r, u32 v) { W8 = 8; W8 = r; W32 = v; }
static void xf(u32 r, u32 v) { W8 = 0x10; W32 = r; W32 = v; }
static void xff(u32 r, float v) { W8 = 0x10; W32 = r; WF = v; }

enum { TEX = 1, TEV = 2, IND = 4, FOG = 8, ATEST = 16, BLEND = 32, ZTEX = 64, LIGHT = 128, PERSP = 256, FMT = 512,
       SCIS = 1024, MIP = 2048, PRIM = 4096, EFMT = 8192, GEN = 16384, ZTEST = 32768 };
#define ALL 0xFFFF

#define RSIZE 0x100000
static u8 *noise, *out;
static float *arr;

static u32 lo, hi, vat[3];
static int cw, ch_;

static void comp(u32 fmt, float range) {
  switch (fmt) {
  case 0: case 1: W8 = rnd() >> 8; break;
  case 2: case 3: W16 = rnd() >> 8; break;
  default: WF = frnd(-range, range);
  }
}
static void color(u32 fmt) {
  u32 v = rnd();
  switch (fmt) {
  case 0: case 3: W16 = v >> 8; break;
  case 1: case 4: W8 = v >> 8; W8 = v >> 16; W8 = v >> 24; break;
  default: W32 = v;
  }
}
static void vertex(u32 f, float range) {
  u32 a = vat[0], b = vat[1], c = vat[2];
  if (lo & 1) W8 = below(10) * 3;
  for (int i = 0; i < 8; i++) if (lo >> (i + 1) & 1) W8 = 30 + below(10) * 3;
  u32 t = lo >> 9 & 3;
  if (t == 1) for (u32 i = 0; i < 2 + (a & 1); i++) comp(a >> 1 & 7, i == 2 && !(f & PERSP) ? 0.9f : range);
  else if (t == 2) W8 = below(255); else if (t == 3) W16 = below(1000);
  t = lo >> 11 & 3;
  if (t) {
    u32 n = a >> 9 & 1 ? 9 : 3;
    if (t == 1) for (u32 i = 0; i < n; i++) comp(a >> 10 & 7, 1.0f);
    else for (u32 i = 0; i < (n == 9 && (a >> 31) ? 3 : 1); i++) if (t == 2) W8 = below(255); else W16 = below(1000);
  }
  for (int i = 0; i < 2; i++) {
    t = lo >> (13 + 2 * i) & 3;
    if (t == 1) color(a >> (14 + 4 * i) & 7); else if (t == 2) W8 = below(255); else if (t == 3) W16 = below(1000);
  }
  for (int i = 0; i < 8; i++) {
    t = hi >> (2 * i) & 3;
    if (!t) continue;
    u32 e, m;
    switch (i) {
    case 0: e = a >> 21 & 1; m = a >> 22 & 7; break;
    case 1: e = b & 1; m = b >> 1 & 7; break;
    case 2: e = b >> 9 & 1; m = b >> 10 & 7; break;
    case 3: e = b >> 18 & 1; m = b >> 19 & 7; break;
    case 4: e = b >> 27 & 1; m = b >> 28 & 7; break;
    case 5: e = c >> 5 & 1; m = c >> 6 & 7; break;
    case 6: e = c >> 14 & 1; m = c >> 15 & 7; break;
    default: e = c >> 23 & 1; m = c >> 24 & 7;
    }
    if (t == 1) for (u32 k = 0; k <= e; k++) comp(m, 2.0f); else if (t == 2) W8 = below(255); else W16 = below(1000);
  }
}

static void setup(u32 f) {
  // Matrices, lights and the rest of transform memory.
  for (int r = 0; r < 64; r++) for (int k = 0; k < 4; k++) xff(r * 4 + k, frnd(-1, 1));
  for (int m = 0; m < 10; m++) for (int r = 0; r < 3; r++) for (int k = 0; k < 4; k++) {
    float v = frnd(-0.25f, 0.25f) + (r == k ? 1.0f : 0.0f);
    if (r == 2 && k == 3) v = f & PERSP ? frnd(-4, -0.5f) : -1.0f;
    if (r == 2 && k < 3 && !(f & PERSP)) v = k == 2 ? 0.9f : 0.0f;
    xff((m * 3 + r) * 4 + k, v);
  }
  for (int k = 0; k < 96; k++) xff(0x400 + k, frnd(-1, 1));
  for (int k = 0; k < 256; k++) xff(0x500 + k, frnd(-1.5f, 1.5f));
  for (int l = 0; l < 8; l++) {
    xf(0x603 + l * 16, rnd());
    for (int k = 4; k < 16; k++) xff(0x600 + l * 16 + k, k < 10 ? frnd(-0.3f, 1.5f) : frnd(-3, 3));
  }
  // Vertex format.
  lo = 1 << 9 | 1 << 13; hi = 0; vat[0] = 1 | 4 << 1 | 5 << 14; vat[1] = 0x80000000; vat[2] = 0;
  u32 ntex = f & TEX ? 1 + (f & (TEV | GEN | IND) ? below(8) : 0) : 0, ncol = f & (TEV | LIGHT) ? 1 + below(2) : 1;
  if (f & (LIGHT | GEN)) { lo |= 1 << 11; vat[0] |= 4 << 10 | below(2) << 9; }
  if (ncol == 2) { lo |= 1 << 15; vat[0] |= 5 << 18; }
  if (f & TEX) for (u32 i = 0; i < ntex; i++) hi |= 1 << (2 * i);
  vat[0] |= 1 << 21 | 4 << 22; vat[1] |= 1 | 4 << 1 | 1 << 9 | 4 << 10 | 1 << 18 | 4 << 19 | 1 << 27 | 4 << 28;
  vat[2] |= 1 << 5 | 4 << 6 | 1 << 14 | 4 << 15 | 1 << 23 | 4 << 24;
  if (f & FMT) {
    u32 pf = below(5);
    lo = rnd() >> 5 & 0x1FF; lo |= (1 + below(3)) << 9; lo |= below(4) << 11 | below(4) << 13 | below(4) << 15;
    hi &= 0; for (u32 i = 0; i < ntex; i++) hi |= below(4) << (2 * i);
    static const u8 frac[5] = {7, 6, 15, 14, 0};
    u32 nf = (u8[]){1, 3, 4, 4, 1}[below(5)];
    vat[0] = below(2) | pf << 1 | frac[pf] << 4 | below(2) << 9 | nf << 10 | below(6) << 14 | below(6) << 18 | (rnd() >> 3 & 1) << 13 | (rnd() >> 3 & 1) << 17 |
             below(2) << 21 | below(5) << 22 | below(8) << 25 | 1 << 30 | below(2) << 31;
    vat[1] = below(2) | below(5) << 1 | below(9) << 4 | below(2) << 9 | below(5) << 10 | below(9) << 13 | below(2) << 18 | below(5) << 19 | below(9) << 22 |
             below(2) << 27 | below(5) << 28 | 1u << 31;
    vat[2] = below(9) | below(2) << 5 | below(5) << 6 | below(9) << 9 | below(2) << 14 | below(5) << 15 | below(9) << 18 | below(2) << 23 | below(5) << 24 | below(9) << 27;
    // Arrays hold values of whichever type the format wants.
    for (u32 i = 0; i < 12; i++) {
      u32 ty = i == 0 ? pf : i == 1 ? nf : i < 4 ? 0 : 9;
      if (i >= 4) {
        u32 k = i - 4; u32 a = vat[0], b = vat[1], c = vat[2];
        ty = (u32[]){a >> 22, b >> 1, b >> 10, b >> 19, b >> 28, c >> 6, c >> 15, c >> 24}[k] & 7;
      }
      float *p = arr + i * 4096;
      for (int k = 0; k < 4096; k++) if (ty == 4) p[k] = frnd(-1.2f, 1.2f); else ((u32 *)p)[k] = rnd();
      cp(0xA0 + i, MEM_VIRTUAL_TO_PHYSICAL(p));
      cp(0xB0 + i, 12);
    }
    DCFlushRange(arr, 12 * 16384);
  }
  cp(0x50, lo & 0x1FFFF); cp(0x60, hi); for (int i = 0; i < 3; i++) cp(0x70 + i * 16, vat[i]);
  int nc = !!(lo >> 13 & 3) + !!(lo >> 15 & 3), nt = 0; for (int i = 0; i < 8; i++) nt += !!(hi >> (2 * i) & 3);
  xf(0x1008, nc | (lo >> 11 & 3 ? (vat[0] >> 9 & 1 ? 2 : 1) : 0) << 2 | nt << 4);
  u32 ma = 0, mb = 0; for (int i = 1; i < 5; i++) ma |= (30 + below(10) * 3) << (6 * i); for (int i = 0; i < 4; i++) mb |= (30 + below(10) * 3) << (6 * i);
  cp(0x30, ma); cp(0x40, mb); xf(0x1018, ma); xf(0x1019, mb);
  // Colour channels.
  xf(0x1009, ncol);
  for (int i = 0; i < 4; i++) xf(0x100A + i, rnd());
  for (int i = 0; i < 4; i++) xf(0x100E + i, f & LIGHT ? (rnd() >> 4 & 0x7E7F) | below(3) << 7 : 1);
  // Texture coordinates.
  xf(0x103F, ntex); xf(0x1012, f & GEN ? below(2) : 0);
  for (u32 i = 0; i < 8; i++) {
    u32 v = (5 + i) << 7;
    if (f & GEN) {
      u32 ty = i && ntex > 1 ? below(4) : 0;
      static const u8 rows[] = {0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
      u32 row = ty == 0 ? rows[below(12)] : 5;
      v = ty << 4 | row << 7 | below(2) << 1 | (row <= 1 || row == 3 || row == 4 ? 1 : below(2)) << 2 | below(i ? i : 1) << 12 | below(8) << 15;
      if (ty >= 2) v = ty << 4 | 2 << 7;
    }
    xf(0x1040 + i, v); xf(0x1050 + i, below(61) | below(2) << 8);
  }
  // Projection and viewport.
  static const float ortho[6] = {1, 0, 1, 0, -0.5f, -1.0f}, per[6] = {1.3f, 0.1f, 1.7f, -0.1f, -0.0101f, -0.101f};
  for (int i = 0; i < 6; i++) xff(0x1020 + i, (f & PERSP ? per : ortho)[i]);
  xf(0x1026, !(f & PERSP)); xf(0x1005, f & PERSP ? below(8) : 0);
  xff(0x101A, 80); xff(0x101B, -60); xff(0x101C, 16777215); xff(0x101D, 80 + 342); xff(0x101E, 60 + 342); xff(0x101F, 16777215);
  bp(0x20, 342 | 342 << 12); bp(0x21, (342 + 119) | (342 + 159) << 12); bp(0x59, 171 | 171 << 10);
  if (f & SCIS) {
    bp(0x20, (300 + below(120)) | (300 + below(160)) << 12); bp(0x21, (400 + below(120)) | (400 + below(160)) << 12);
    bp(0x59, (150 + below(40)) | (150 + below(40)) << 10);
    if (!below(3)) bp(0x59, rnd() >> 6);
    if (!below(3)) xff(0x101D, frnd(300, 500));
  }
  // Textures.
  for (u32 i = 0; i < 8; i++) {
    u32 b = 0x80 + (i & 3) + (i >> 2) * 0x20, fm = (u8[]){0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 14}[below(11)];
    u32 w = f & MIP ? 1 << below(7) : 1 + below(64), h = f & MIP ? 1 << below(7) : 1 + below(64);
    bp(b, f & MIP ? (rnd() >> 6 & 0x1FFFF & ~0x6F) | below(3) | below(3) << 2 | below(3) << 5 : below(3) | below(3) << 2 | below(2) * 0x90);
    bp(b + 4, f & MIP ? below(60) | below(100) << 8 : 0);
    bp(b + 8, (w - 1) | (h - 1) << 10 | fm << 20);
    bp(b + 0xC, below(0x4000) | 3 << 15 | 3 << 18 | (f & FMT ? (below(4) == 0) << 21 : 0));
    bp(b + 0x10, below(0x4000) | 3 << 15 | 3 << 18);
    bp(b + 0x14, (MEM_VIRTUAL_TO_PHYSICAL(noise) + (below(RSIZE / 2) & ~31)) >> 5);
    bp(b + 0x18, below(0x3C0) | below(3) << 10);
    bp(0x30 + i * 2, below(200)); bp(0x31 + i * 2, below(200));
  }
  // TEV.
  u32 stages = f & TEV ? 1 + below(16) : 1, nind = f & IND ? below(5) : 0;
  u32 cull = f & PRIM ? below(3) : 0;
  bp(0x00, ntex | ncol << 4 | (stages - 1) << 10 | cull << 14 | nind << 16);
  for (int i = 0; i < 8; i++) {
    u32 o = 0;
    for (int k = 0; k < 2; k++) o |= (below(8) | (ntex ? below(ntex) : 0) << 3 | (f & TEX ? (f & TEV ? below(4) != 0 : 1) : 0) << 6 | (f & TEV ? (u8[]){0, 1, 5, 6, 7}[below(5)] : 0) << 7) << (12 * k);
    bp(0x28 + i, o);
    bp(0xF6 + i, f & TEV ? rnd() >> 4 : (i & 1 ? 0xE : 4));
    bp(0xE0 + i, rnd() >> 4 & 0x7FFFFF); bp(0xE0 + i, (rnd() >> 4) | 0x800000);
  }
  for (int i = 0; i < 16; i++) {
    bp(0xC0 + i * 2, f & TEV ? rnd() >> 4 : f & TEX ? 0x08F8AF : 0x08FFFA);
    bp(0xC1 + i * 2, f & TEV ? rnd() >> 4 : f & TEX ? 0x08F2F0 & ~15 : 0x08FFD0);
    bp(0x10 + i, f & IND ? rnd() >> 5 & 0x1FFFFF & ~(nind ? 0 : 0x1FFFFF) & ~(nind < 4 ? 2 : 0) & ~(nind < 2 ? 1 : 0) : 0);
    if (f & IND && (rnd() & 0x100)) bp(0x10 + i, 0);
  }
  if (f & IND) {
    for (int i = 0; i < 9; i++) bp(6 + i, rnd() >> 4);
    for (int i = 0; i < 9; i += 3) { bp(6 + i, (rnd() >> 4 & 0x3FFFFF) | below(4) << 22); bp(7 + i, (rnd() >> 4 & 0x3FFFFF) | below(4) << 22); bp(8 + i, (rnd() >> 4 & 0x3FFFFF) | below(2) << 22); }
    bp(0x25, rnd() >> 5); bp(0x26, rnd() >> 5);
    u32 r = 0; for (int i = 0; i < 4; i++) r |= (below(8) | (ntex ? below(ntex) : 0) << 3) << (6 * i);
    bp(0x27, r);
  }
  // Fog, tests and blending.
  bp(0xF3, f & ATEST ? rnd() >> 5 : 0x3F0000);
  bp(0xF4, rnd() >> 5); bp(0xF5, f & ZTEX ? below(3) | below(3) << 2 : 0);
  bp(0xF1, 0);
  if (f & FOG) {
    bp(0xE8, (342 + below(160)) | below(2) << 10); for (int i = 0; i < 5; i++) bp(0xE9 + i, (0x80 + below(0x200)) | (0x80 + below(0x200)) << 12);
    bp(0xEE, below(2048) | (110 + below(20)) << 11); bp(0xEF, 0x700000 + below(0x900000)); bp(0xF0, below(3));
    bp(0xF1, below(2048) | (110 + below(20)) << 11 | below(2) << 20 | (u8[]){0, 2, 4, 5, 6, 7}[below(6)] << 21); bp(0xF2, rnd() >> 4);
  }
  bp(0x40, f & ZTEST ? 1 | below(8) << 1 | (below(4) != 0) << 4 : 0x1F);
  bp(0x43, (f & EFMT ? below(3) : 0) | (f & ZTEX ? 0 : below(2)) << 6);
  bp(0x41, f & BLEND ? (rnd() >> 4 & 0xFFFF) | (below(4) ? 0x18 : 0) : 0x18);
  bp(0x42, f & BLEND ? rnd() >> 5 & 0x1FF : 0);
}

static void primitives(u32 f, u32 n) {
  while (n--) {
    u32 p = f & PRIM ? below(8) : 2, k = p == 2 ? 6 : 3 + below(6);
    if (p == 1) p = 0;
    if (f & PRIM) bp(0x22, below(60) | below(60) << 8 | below(6) << 16 | below(6) << 19);
    float r = f & PERSP ? frnd(1, 5) : 1.1f;
    W8 = 0x80 | p << 3; W16 = k;
    while (k--) vertex(f, r);
  }
}

static void copy(u32 x, u32 y, u32 w, u32 h, void *to, u32 stride, u32 v) {
  bp(0x49, x | y << 10); bp(0x4A, (w - 1) | (h - 1) << 10); bp(0x4B, MEM_VIRTUAL_TO_PHYSICAL(to) >> 5); bp(0x4D, stride >> 5); bp(0x52, v);
}
static void wipe(void *p, u32 n) { memset(p, 0x5A, n); DCFlushRange(p, n); }

#ifdef ONLY
static void dump(char k, const u8 *p, u32 n);
#endif
static void scene(u32 id, u32 f, int quiet) {
  seed = 0x9E3779B9u * (id + 1) | 1; for (int i = 0; i < 8; i++) rnd();
  W8 = 0x48; bp(0x66, 0x1000); bp(0x66, 0x1100);
  bp(0xFE, 0xFFFFFF);
  bp(0x55, 1023); bp(0x56, 1023); bp(0x57, 0xAAA);
  setup(f);
  // Clear through a copy, as games do.
  bp(0x4F, rnd() >> 8 & 0xFFFF); bp(0x50, rnd() >> 8 & 0xFFFF); bp(0x51, f & ZTEST ? 0xFFFFFF - below(0x800000) : 0xFFFFFF);
  u32 bm = f & BLEND ? (rnd() >> 4 & 0xFFFF) | 0x18 : 0x18, zm = f & ZTEST ? 1 | below(8) << 1 | 16 : 0x1F;
  bp(0x41, 0x18); bp(0x40, 0x1F);
  copy(0, 0, 176, 136, out, 0x400, 6 << 4 | 1 << 11);
  bp(0x41, bm); bp(0x40, zm);
  for (int d = 0; d < 3; d++) primitives(f, 3);
  bp(0x65, 0);
  u32 pe = (f & EFMT ? 0 : 0);
  (void)pe;
  GX_DrawDone();
  wipe(out, 0x80000);
  u32 stride = (160 / 4) * 64;
  copy(0, 0, 160, 120, out, stride, 6 << 4 >> 0 | 0);
  u8 *o2 = out + 0x20000, *o3 = out + 0x40000, *o4 = out + 0x60000;
  u32 kinds = below(12); if (kinds == 6) kinds = 4; if (kinds == 1) kinds = 8;
  u32 target = (kinds & 7) << 4 | (kinds >> 3) << 3;
  copy(below(16) * 2, below(16) * 2, 1 + below(140), 1 + below(90), o2, 0x800, target | below(2) << 9 | below(2) << 15 | below(2) << 16);
  u32 ys = below(3) ? 256 : 129 + below(127); bp(0x4E, ys); u32 w0 = below(22), w1 = below(20), w2 = below(20);
  if (below(2)) { bp(0x53, w0 | w1 << 6 | w2 << 12 | 10 << 18); bp(0x54, w2 | w1 << 6 | w0 << 12); } else { bp(0x53, 0 | 0 << 6 | 21 << 12 | 22 << 18); bp(0x54, 21); }
  u32 ty = below(20);
  u32 xh = 60 + below(40), inv = below(2);
  copy(0, ty, 160, xh, o3, 320, 1 << 14 | below(4) | below(4) << 7 | inv << 10);
  u32 lines = inv ? (u32)(xh * (256.0f / ys)) : xh * ys / 256; // one stale line may follow in Dolphin
  GX_DrawDone();
  u32 px = *(vu16 *)0xCC00100E;
  (void)px;
  u32 bb = 0; for (int i = 0; i < 4; i++) bb = bb << 8 ^ ((vu16 *)0xCC001010)[i];
  bp(0x43, 3); copy(0, 0, 160, 120, o4, stride, 6 << 4);
  GX_DrawDone();
  DCInvalidateRange(out, 0x80000);
  if (quiet) return;
  report('c', id, crc(out, stride * 30)); report('z', id, crc(o4, stride * 30)); report('t', id, crc(o2, 0x20000)); report('x', id, crc(o3, 320 * lines)); report('b', id, bb);
#ifdef ONLY
  report('p', ys, inv << 28 | xh << 16 | ty); report('k', kinds, 0);
  if (id == ONLY) { dump('c', out, 0x20000); dump('t', o2, 0x20000); dump('x', o3, 320 * lines); dump('z', o4, 0x20000); }
#endif
}

#ifdef ONLY
// Detailed dump of one buffer: every 32-byte line that isn't the fill pattern.
static void dump(char k, const u8 *p, u32 n) {
  for (u32 i = 0; i < n; i += 32) {
    int same = 1; for (int j = 0; j < 32; j++) same &= p[i + j] == 0x5A;
    if (same) continue;
    char b[90], *q = b; *q++ = 'D'; *q++ = k; *q++ = ' '; q = hex(q, i, 5); *q++ = ' ';
    for (int j = 0; j < 32; j += 4) { q = hex(q, *(u32 *)(p + i + j), 8); }
    *q = 0; uart(b);
  }
}
#endif

int main(void) {
  VIDEO_Init();
  GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
  void *fb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
  VIDEO_Configure(mode); VIDEO_SetNextFramebuffer(fb); VIDEO_SetBlack(FALSE); VIDEO_Flush();
  void *fifo = memalign(32, 256 * 1024); memset(fifo, 0, 256 * 1024);
  GX_Init(fifo, 256 * 1024);
  for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1; tab[i] = c; }
  noise = memalign(32, RSIZE); out = memalign(32, 0x80000); arr = memalign(32, 12 * 16384);
  seed = 12345; for (u32 i = 0; i < RSIZE / 4; i++) ((u32 *)noise)[i] = rnd();
  // Smoother content in the second half, so filtering errors aren't drowned in noise.
  DCFlushRange(noise, RSIZE);
  uart("BENCH start");
  bp(0x64, MEM_VIRTUAL_TO_PHYSICAL(noise) >> 5); bp(0x65, 0x3FF << 10);
  bp(0x64, (MEM_VIRTUAL_TO_PHYSICAL(noise) + 0x8000) >> 5); bp(0x65, 0x40 | 0x3FF << 10);
  for (u32 k = 0; k < 14; k++) { bp(0x64, (MEM_VIRTUAL_TO_PHYSICAL(noise) + 0x8000 * k) >> 5); bp(0x65, (0x40 * k) | 0x400 << 10); }
  static const u32 first[] = {0, TEX, TEV, TEX | TEV, TEX | IND, FOG, ATEST, BLEND, TEX | ZTEX, LIGHT, PERSP, FMT, SCIS, TEX | MIP, PRIM, EFMT, TEX | GEN, ZTEST};
  u32 n = sizeof first / 4;
  for (u32 i = 0; i < SCENES; i++) {
    u32 f;
    if (i < n * 4) f = first[i % n]; else { seed = i * 0x01000193u | 1; for (int k = 0; k < 8; k++) rnd(); f = rnd() >> 7 & ALL; if (i & 1) f |= TEX | TEV; if (f & (IND | ZTEX | MIP | GEN)) f |= TEX; if (f & ZTEX) f |= TEX; }
#ifdef ONLY
    if (i == ONLY)
#endif
    scene(i, f, 0);
  }
  uart("BENCH end");
  *(vu32 *)0xCC003024 = 0;
  for (;;);
}
