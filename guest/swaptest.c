// Goes through a disc change the way the SDK's DVD library does: stops the motor, watches the lid, resets the
// drive, reads the new disc's header and carries on; then back to the first disc. Also resets the drive in
// the middle of things, and at the end the whole console once. Needs an emulator that swaps the discs when the motor stops.
typedef unsigned int u32; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define DI ((volatile u32 *)0xCC006000)
#define AI ((volatile u32 *)0xCC006C00)
#define BUF ((u8 *)0x80800000)
#define PI ((volatile u32 *)0xCC003000)
#define TB 40500000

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
static u32 tb(void) { u32 v; asm volatile("mftb %0" : "=r"(v)); return v; }
static void wait(u32 n) { u32 t = tb(); while (tb() - t < n); }
static u32 sum(const u8 *p, u32 n) { u32 h = 0x811C9DC5; for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 16777619; return h; }

static u32 id;
static void d(u32 v) { report("d", id++, v); }
static void t(u32 v) { report("t", id - 1, v); }
static u32 to = (u32)BUF & 0x03FFFFFF;
// Runs a command and prints how it ended, the drive's answer and, for a transfer, the data.
static void run(u32 a, u32 b, u32 c, u32 len) {
  for (u32 p = 0; p < len; p += 4) *(volatile u32 *)(BUF + p) = 0;
  asm volatile("sync"); for (u32 p = 0; p < len; p += 32) asm volatile("dcbf 0,%0" : : "r"(BUF + p)); asm volatile("sync");
  DI[0] = 0x2A | 0x54; DI[2] = a; DI[3] = b; DI[4] = c; DI[5] = to; DI[6] = len; DI[8] = 0;
  u32 at = tb();
  DI[7] = len ? 3 : 1;
  while (DI[7] & 1);
  at = tb() - at;
  d(DI[0]); t(at); d(DI[8]); d(DI[6]);
  DI[0] = 0x2A | 0x54; // or the lid could not be told from it
  if (len) d(sum(BUF, len));
}
static void error(void) { run(0xE0000000, 0, 0, 0); }
// Waits for the lid to move, with its interrupt on, and prints what the registers said.
static void lid(void) {
  u32 at = tb();
  while (!(PI[0] & 4) && tb() - at < 3 * TB);
  t(tb() - at); d(DI[1]); d(PI[0] & 4); d(DI[1] & 1);
  DI[1] = 6; d(DI[1]); d(PI[0] & 4);
}
static void reset(void) { u32 v = PI[9]; PI[9] = (v & ~4) | 1; wait(486); PI[9] = v | 4 | 1; }
static void header(void) {
  error();
  run(0xA8000000, 0x100000 >> 2, 0x40, 0x40);     // before the ID was read
  error();
  run(0xA8000040, 0, 0x20, 0x20); d(BUF[6]);
  error();
  run(0xE4010000, 0, 0, 0);
  run(0xE1000000, 0x1000000 >> 2, 0x20000, 0); run(0xE2000000, 0, 0, 0);
  run(0xA8000000, 0x100000 >> 2, 0x20000, 0x20000);
  run(0xE4000000, 0, 0, 0);                       // too late
  error(); run(0xE1010000, 0, 0, 0);
}
void cmain(void) {
  uart("BENCH start");
  id = 0;
  d(*(volatile u8 *)0x80000006); d(DI[1]); DI[1] = 4; d(DI[1]); PI[9] = 7;
  run(0xA8000000, 0x100000 >> 2, 0x8000, 0x8000);
  reset(); header();                              // a drive reset without a new disc
  for (int k = 0; k < 3; k++) {
    id = 0x100 * (k + 1);
    DI[1] = 6; d(PI[0] & 4);
    run(0xE3000000, 0, 0, 0); error();
    run(0xA8000000, 0x100000 >> 2, 0x40, 0x40); error();
    lid(); error(); run(0xA8000040, 0, 0x20, 0x20); error();
    lid(); error(); run(0xA8000040, 0, 0x20, 0x20); error();
    if (k != 1) reset();
    header();
  }
  id = 0x400; DI[1] = 6; run(0xE3020000, 0, 0, 0); lid(); error(); lid(); reset(); header();
  // The lid opens, and later closes on the other disc, while a long read runs: it gets the old disc's data.
  for (int k = 0; k < 2; k++) {
    id = 0x500 + k * 0x40;
    u32 len = k ? 0xC00000 : 0x300000;
    DI[1] = 6; run(0xE3000000, 0, 0, 0); reset(); run(0xA8000040, 0, 0x20, 0x20); d(BUF[6]);
    run(0xA8000000, 0x100000 >> 2, len, len);
    d(DI[1]); error(); wait(2 * TB); d(DI[1]); DI[1] = 6; error();
    reset(); run(0xA8000040, 0, 0x20, 0x20); d(BUF[6]);
  }
  // What a game writes to restart the console only resets the drive.
  id = 0x600; PI[9] = 0; d(PI[9]); error(); run(0xA8000040, 0, 0x20, 0x20); PI[9] = 7; error();
  uart("BENCH end");
  PI[9] = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
