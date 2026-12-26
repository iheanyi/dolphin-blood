// Exercises the disc drive through its registers. Prints a checksum of every result (`d`), and how
// long each command took in time base ticks (`t`), for comparison with a reference emulator.
typedef unsigned int u32; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define DI ((volatile u32 *)0xCC006000)
#define AI ((volatile u32 *)0xCC006C00)
#ifndef READS
#define READS 300
#endif
#define BUF ((u8 *)0x80800000)
#define DISC_SIZE 0x1800000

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
  for (int i = 12; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(id >> i) & 15];
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; uart(b);
}
static u32 seed = 0x2468ACE1;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 tb(void) { u32 v; asm volatile("mftb %0" : "=r"(v)); return v; }
static void wait(u32 n) { u32 t = tb(); while (tb() - t < n); }
static u32 sum(const u8 *p, u32 n) { u32 h = 0x811C9DC5; for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 16777619; return h; }

static u32 took;
// Runs one command and returns a checksum of the registers it leaves behind.
static u32 command(u32 a, u32 b, u32 c, u32 to, u32 len) {
  DI[0] = 0x2A | 0x54; DI[1] = 2;
  DI[2] = a; DI[3] = b; DI[4] = c; DI[5] = to; DI[6] = len; DI[8] = 0;
  u32 t = tb();
  DI[7] = len ? 3 : 1;
  while (DI[7] & 1);
  took = tb() - t;
  u32 r[9]; for (int i = 0; i < 9; i++) r[i] = DI[i];
  return sum((u8 *)r, 36);
}
static u32 id;
static void run(u32 a, u32 b, u32 c, u32 to, u32 len) {
  u32 v = command(a, b, c, to, len);
  if (len) { asm volatile("sync"); for (u32 p = 0; p < len; p += 32) asm volatile("dcbi 0,%0" : : "r"(to | 0x80000000 + p)); v ^= sum(BUF, len); }
  report("t", id, took); report("d", id++, v);
}
void cmain(void) {
  uart("BENCH start");
  u32 to = (u32)BUF & 0x03FFFFFF;
  report("low", 0, sum((u8 *)0x80000000, 0x20)); report("low", 1, *(u32 *)0x80000038);
  report("low", 2, DI[0]); report("low", 3, DI[1]); report("low", 4, DI[9]);
  run(0x12000000, 0, 0x20, to, 0x20);
  run(0xE4010000, 0, 0, 0, 0);                    // streaming on
  run(0xA8000040, 0, 0x20, to, 0x20);
  run(0xE4000000, 0, 0, 0, 0);                    // too late now
  run(0xE0000000, 0, 0, 0, 0);
  for (u32 i = 0; i < READS; i++) {
    u32 len = (rnd() >> 8 & ((1u << (5 + rnd() % 15)) - 1) & ~31u) + 32;
    u32 at = rnd() & 1 ? rnd() % ((DISC_SIZE - len) / 4) * 4 : (i * 0x9000 + 0x100000);
    u32 most = rnd() % 8 ? len : len / 2 + 32;
    run(0xA8000000, at >> 2, len, to, most & ~31u);
    if (rnd() % 3 == 0) wait(rnd() % 4000000);
  }
  run(0xA8000000, 0x57058000 / 4 - 8, 0x40, to, 0x40);  // off the end
  run(0xE0000000, 0, 0, 0, 0);
  run(0xAB000000, 0x1000, 0, 0, 0);
  run(0xAD000000, 0, 0, 0, 0); run(0x55000000, 0, 0, 0, 0); run(0xDA000000, 0, 0, to, 0x40);
  run(0xE0000000, 0, 0, 0, 0); run(0xE0000000, 0, 0, 0, 0);
  // Streamed audio: two queued tracks, polled as they play.
  AI[1] = 0xC0C0; AI[0] = 0x23;
  run(0xE1000000, 0x1000000 >> 2, 0x20000, 0, 0);
  run(0xE1000000, 0x1040000 >> 2, 0x10000, 0, 0);
  for (u32 i = 0; i < 24; i++) {
    wait(4050000);
    u32 v = 0;
    for (u32 k = 0; k < 4; k++) { command(0xE2000000 | k << 16, 0, 0, 0, 0); v = v * 31 + DI[8]; }
    report("s", i, v);
    if (i == 14) command(0xE1000000, 0, 0, 0, 0);
  }
  run(0xE1010000, 0, 0, 0, 0);
  run(0xE1020000, 0, 0, 0, 0);
  run(0xE3000000, 0, 0, 0, 0);
  run(0xA8000000, 0, 0x20, to, 0x20);
  run(0xE0000000, 0, 0, 0, 0);
  uart("BENCH end");
  *(volatile u32 *)0xCC003024 = 0;
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
