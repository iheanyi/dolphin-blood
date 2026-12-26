// Boots random programs on the audio DSP and prints a checksum of its registers and data memory
// after each group. -DPROGRAMS=n sets the count; -DONLY=k prints program k in full instead, -DFIRST=n skips the first n.
typedef unsigned int u32; typedef unsigned char u8; typedef unsigned short u16; typedef signed char s8;
#define EXI ((volatile u32 *)0xCC006800)
#define DSP ((volatile u16 *)0xCC005000)
#define CODE ((u16 *)0x81000000)
#define DUMP ((u16 *)0x81010000)
#define SOUND ((u16 *)0x81020000)
#ifndef PROGRAMS
#define PROGRAMS 4096
#endif
#ifndef FIRST
#define FIRST 0
#endif
#define GROUP 8

static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static void report(const char *tag, u32 id, u32 v) {
  static char b[64]; int n = 0;
  const char *p = "BENCH "; while (*p) b[n++] = *p++;
  while (*tag) b[n++] = *tag++;
  for (int i = 16; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(id >> i) & 15];
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; uart(b);
}

static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 below(u32 n) { return (rnd() >> 7) % n; }
static u32 at;
static void w(u32 v) { CODE[at++] = v; }
static u32 value(void) {
  switch (below(6)) {
  case 0: return below(4);
  case 1: return 0xFFFF - below(4);
  case 2: return 0x8000 - 1 + below(3);
  case 3: return below(256);
  default: return rnd() >> 9 & 0xFFFF;
  }
}
// Registers a random move may target: not addresses, indices, stacks or CR.
static u32 target(void) { static const u8 r[] = {8,9,10,11,16,17,19,20,21,22,23,24,25,26,27,28,29,30,31,30,31,28,24,26}; return r[below(sizeof r)]; }

// One random instruction. `simple` allows only what may sit at the end of a loop.
static void insn(int simple) {
  u32 k = below(100);
  if (k < 60) { w(0x3000 + below(0xD000)); return; }
  if (k < 66) { static const u8 b[] = {0x04, 0x08, 0x0C}; w(b[below(3)] + below(4)); return; }
  if (k < 68) { w(0x0010 + below(16)); return; }
  if (k < 70) { w((below(2) ? 0x1200 : 0x1300) + below(8)); return; }
  if (k < 74) { w(0x1400 + below(0x200)); return; }
  if (k < 76) { w(0x02CA + below(2)); return; }
  if (k < 78) { w(0x0400 + below(0x400)); return; }
  if (k < 80) { w(0x0800 + below(0x800)); return; }
  if (k < 82) { w(0x0210 + below(2) * 0x100 + below(16)); return; }
  if (k < 85) { w(0x1C00 | target() << 5 | (simple ? 16 + below(16) : below(32))); return; }
  if (k < 88) { w(0x1800 | below(4) << 7 | below(4) << 5 | target()); return; }
  if (k < 91) { w(0x1A00 | below(4) << 7 | below(4) << 5 | (16 + below(16))); return; }
  if (k < 92) { w(0x2000 | below(0x800)); return; }
  if (k < 93) { w((below(3) ? 0x2C00 : 0x2800) | below(below(2) ? 0x200 : 0x100)); return; }
  if (simple) { w(0x8000 | below(0x1000)); return; }
  if (k < 95) { static const u8 b[] = {0x00, 0x20, 0x40, 0x60, 0x80, 0xA0, 0xC0}; w(0x0200 | below(2) << 8 | b[below(7)]); w(value()); return; }
  if (k < 96) { w(0x0080 | target()); w(value()); return; }
  if (k < 97) { w(0x00C0 | target()); w(below(0x1800)); return; }
  if (k < 98) { w(0x00E0 | (16 + below(16))); w(below(0x1000)); return; }
  w(0x1600 | below(0x80)); w(value());
}

static void program(u32 id) {
  seed = id * 0x01000193 | 1;
  for (int i = 0; i < 8; i++) rnd();
  at = 0;
  w(0x029F); w(0x0010);
  for (int i = 1; i < 8; i++) { w(0x0008 | (i & 3)); w(0x02FF); }
  // Accelerator: random format over a small window of auxiliary memory.
  static const u8 fmt[] = {0x00, 0x00, 0x0A, 0x19, 0x05, 0x16, 0x1E, 0x2A};
  u32 start = below(0x8000) & (below(4) ? ~15u : ~0u), len = 8 + below(60);
  u32 acc[][2] = {{0xFFD1, fmt[below(8)]}, {0xFFD4, start >> 16}, {0xFFD5, start}, {0xFFD6, 0}, {0xFFD7, start + len},
    {0xFFD8, 0}, {0xFFD9, start + below(len)}, {0xFFDA, below(128)}, {0xFFDB, value()}, {0xFFDE, value()}, {0xFFDF, value()}, {0xFFDC, value()}};
  for (u32 i = 0; i < sizeof acc / sizeof *acc; i++) { w(0x1600 | (acc[i][0] & 0xFF)); w(acc[i][1]); }
  for (int i = 0; i < 16; i++) { w(0x16A0 + i); w(value()); }
  for (int r = 0; r < 32; r++) {
    u32 v = value();
    if (r < 4) v = below(0xF00);
    if (r >= 4 && r < 8) v = below(2) ? below(16) : 0 - below(16);
    if (r >= 8 && r < 12) v = below(3) ? 0xFFFF : (1u << below(9)) - 1 + (below(4) ? 0 : below(20));
    if (r >= 12 && r < 16) v = 0x700 + r;
    if (r == 18) v = 0;
    if (r == 19) v &= ~0x4000 | (below(3) ? 0 : 0x4000);
    w(0x0080 | r); w(v);
  }
  u32 n = 8 + below(40), fix[4], nf = 0;
  for (u32 i = 0; i < n; i++) {
    u32 k = below(40);
    if (k == 0) { w(0x1000 | below(9)); insn(1); }
    else if (k == 1 || k == 2) { // block loop, now and then skipped
      w(0x1100 | below(6)); u32 end = at; w(0);
      for (u32 j = below(4); j; j--) insn(1);
      insn(1); CODE[end] = at - 1;
    }
    else if (k == 3) { w(0x0270 | below(16)); insn(0); }
    else if (k == 4) { w(0x0290 | below(16)); u32 to = at; w(0); insn(0); insn(0); CODE[to] = at; }
    else if (k == 5 && nf < 4) { w(0x02B0 | below(16)); fix[nf++] = at; w(0); }
    else if (k == 6) { w(0x00C0 | (24 + below(8))); w(below(3) ? 0xFFDD : 0xFFD3); }
    else insn(0);
  }
  w(0x029F); u32 over = at; w(0);
  for (u32 i = 0; i < nf; i++) { CODE[fix[i]] = at; insn(0); insn(0); w(0x02D0 | below(16)); w(0x02DF); }
  CODE[over] = at;
  // Store every register (stacks three deep) and the accelerator's, then copy data memory out.
  w(0x00F3); w(0x0F93);
  w(0x8E00);
  for (int r = 0; r < 32; r++) { w(0x00E0 | r); w(0x0F40 + r); }
  for (int k = 1; k < 3; k++) for (int r = 12; r < 16; r++) { w(0x00E0 | r); w(0x0F60 + k * 4 + r - 12); }
  for (int k = 0; k < 7; k++) { w(0x00DE); w(0xFFD8 + (k == 6 ? 6 : k == 5 ? -1 : k)); w(0x00FE); w(0x0F70 + k); }
  w(0x16C9); w(1); w(0x16CD); w(0); w(0x16CE); w(0x0101); w(0x16CF); w(0); w(0x16CB); w(0x2000);
  w(0x16FC); w(id >> 16 & 0x7FFF); w(0x16FD); w(id);
  w(0x16FB); w(1);
  w(0x0021);
}
static u32 spins;
static int run(void) {
  DSP[5] = 0x0804;
  DSP[5] = 0x0000;
  for (spins = 0; spins < 400000; spins++) if (DSP[5] & 4) {
    u32 hi = DSP[2], lo = DSP[3];
    seed = hi << 16 | lo;
    DSP[5] = 0x0084;
    return 1;
  }
  DSP[5] = 0x0004;
  return 0;
}

void cmain(void) {
  asm volatile("mtspr 912,%0" : : "r"(0));
  uart("BENCH start");
  // Noise for the accelerator, copied to auxiliary memory.
  seed = 12345;
  for (int i = 0; i < 0x8000; i++) SOUND[i] = rnd() >> 8;
  *(volatile u32 *)0xCC005020 = 0x01020000; *(volatile u32 *)0xCC005024 = 0; *(volatile u32 *)0xCC005028 = 0x10000;
  while (!(DSP[5] & 0x20));
  DSP[5] = 0x0805 | 0x20;
  u32 h = 0;
  for (u32 p = FIRST; p < PROGRAMS; p++) {
#ifdef ONLY
    if (p + 1 < ONLY || p > ONLY) continue;
#endif
    for (int i = 0; i < 0x1000; i++) DUMP[i] = 0;
    program(p);
    u32 size = at;
    int ok = run();
    h = h * 0x01000193 ^ seed ^ ok;
    for (int i = 0; i < 0x1000; i++) h = (h ^ DUMP[i]) * 0x01000193;
#ifdef ONLY
    if (p == ONLY) {
      report("ok", ok, seed); report("spins", 0, 0);
      for (u32 i = 0; i < size; i++) report("code", i, CODE[i]);
      for (u32 i = 0; i < 0x1000; i++) if (DUMP[i]) report("dram", i, DUMP[i]);
    }
#else
    if (!ok) report("hang", p, 0);
    if (p % GROUP == GROUP - 1) { report("g", p / GROUP, h); h = 0; }
#endif
  }
  uart("BENCH end");
  *(volatile u32 *)0xCC003024 = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8100\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
