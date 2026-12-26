// Exercises the expansion, serial and video interfaces through their registers: boot ROM chip,
// memory cards in both slots, controllers and beam timing. Prints results (`d`) and durations in time
// base ticks (`t`) for comparison with a reference emulator. Erases what is on the cards.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define SI ((volatile u32 *)0xCC006400)
#define PI ((volatile u32 *)0xCC003000)
#define VI ((volatile u16 *)0xCC002000)
#define BUF ((u8 *)0x80800000)
#define CARD_LEN 0x80000
#ifndef OPS
#define OPS 160
#endif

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


static u32 id;
// Printing uses channel 0, so results wait while a device is selected.
static struct { const char *tag; u32 id, v; } queue[64];
static u32 held, queued;
static void out(const char *tag, u32 n, u32 v) {
  if (!held) { report(tag, n, v); return; }
  queue[queued].tag = tag; queue[queued].id = n; queue[queued++].v = v;
}
static void d(u32 v) { out("d", id++, v); }
static void t(u32 v) { out("t", id - 1, v); }
static void flush(u32 n) { asm volatile("sync"); for (u32 p = 0; p < n; p += 32) asm volatile("dcbf 0,%0" : : "r"(BUF + p)); asm volatile("sync"); }

// ---- Expansion ----
static u32 chan;
static void sel(u32 dev) {
  EXI[chan * 5] = (dev << 7) | (3 << 4) | (EXI[chan * 5] & 0x405);
  held = dev;
  if (!dev) { for (u32 i = 0; i < queued; i++) report(queue[i].tag, queue[i].id, queue[i].v); queued = 0; }
}
// One immediate transfer without waiting for the interrupt; kind 0 reads, 1 writes, 2 exchanges.
static u32 imm(u32 v, int n, int kind) {
  volatile u32 *e = EXI + chan * 5;
  e[4] = v; e[3] = ((n - 1) << 4) | (kind << 2) | 1;
  while (e[3] & 1);
  return e[4];
}
static void dma(u32 n, int kind) {
  volatile u32 *e = EXI + chan * 5;
  e[0] = e[0] | 8;
  e[1] = (u32)BUF & 0x03FFFFFF; e[2] = n; e[3] = (kind << 2) | 3;
  u32 at = tb();
  while (!(e[0] & 8) && tb() - at < 100000000);
  t(tb() - at);
}
static void chip(u32 cmd, u32 words) {
  chan = 0; sel(2); imm(cmd, 4, 1);
  u32 h = 0;
  for (u32 i = 0; i < words; i++) h = h * 31 + imm(0, 4, 0);
  sel(0); d(h);
}
static u32 status(void) { sel(1); imm(0x83000000, 2, 1); u32 v = imm(0, 1, 0); sel(0); return v; }
static void clear(void) { sel(1); imm(0x89000000, 1, 1); sel(0); }
static u32 address(u32 op, u32 a) { return op << 24 | (a >> 17 & 0x7F) << 16 | (a >> 9 & 0xFF) << 8 | (a >> 7 & 3); }
// Waits for the card's interrupt and acknowledges it.
static void finish(void) {
  volatile u32 *e = EXI + chan * 5; u32 at = tb();
  while (!(e[0] & 2) && tb() - at < 4000000);
  t(tb() - at); d(e[0]); d(status()); clear(); e[0] = e[0] | 2; d(e[0]); d(status());
}
static void erase(u32 a) { sel(1); imm(address(0xF1, a), 3, 1); sel(0); d(status()); finish(); }
static void program(u32 a, u32 n, int how) {
  for (u32 i = 0; i < n; i++) BUF[i] = rnd();
  sel(1); imm(address(0xF2, a), 4, 1); imm((a & 0x7F) << 24, 1, 1);
  if (how) { flush(n); dma(n, 1); } else for (u32 i = 0; i < n; i += 4) imm(*(u32 *)(BUF + i), 4, 1);
  sel(0); finish();
}
static void readback(u32 a, u32 n, int how) {
  sel(1); imm(address(0x52, a), 4, 1); imm((a & 0x7F) << 24, 1, 1); imm(0, 4, 1);
  if (how) {
    for (u32 i = 0; i < n; i++) BUF[i] = 0; flush(n); dma(n, 0);
    for (u32 p = 0; p < n; p += 32) asm volatile("dcbi 0,%0" : : "r"(BUF + p));
    d(sum(BUF, n));
  } else { u32 h = 0; for (u32 i = 0; i < n; i += 4) h = h * 31 + imm(0, 4, 0); d(h); }
  sel(0);
}
static void cards(void) {
  for (chan = 0; chan < 2; chan++) {
    sel(1); imm(0, 2, 1); d(imm(0, 4, 0)); d(imm(0, 3, 0)); sel(0);
    sel(1); imm(0x85000000, 2, 1); d(imm(0, 2, 0)); d(imm(0, 1, 0)); sel(0);
    d(status()); clear(); d(status());
    sel(1); imm(0x81010000, 2, 1); sel(0);
    sel(1); imm(0x53000000, 4, 1); d(imm(0, 4, 0)); sel(0);
    for (u32 b = 0; b < 5; b++) readback(b * 0x2000, 0x2000, 1);
  }
  for (u32 i = 0; i < OPS; i++) {
    chan = rnd() & 1;
    u32 a = rnd() % CARD_LEN;
    switch (rnd() % 6) {
      case 0: erase(a & ~0x1FFF); break;
      case 1: program(a & ~0x7F, 128, 0); break;
      case 2: program(a & ~0x7F, 128, 1); break;
      case 3: readback(a & ~0x1FF, 512, 1); break;
      case 4: readback(a & ~3, 64, 0); break;
      case 5: program(a & ~3, 4 + (rnd() & 0x7C), 0); break;
    }
  }
  // Interrupts reach the processor interface only when unmasked.
  chan = 0; clear(); d(PI[0] & 0x10);
  EXI[0] = EXI[0] | 1; sel(1); imm(address(0xF1, 0x40000), 3, 1); sel(0);
  wait(20000); d(PI[0] & 0x10); d(EXI[0]); EXI[0] = 0; d(PI[0] & 0x10); clear(); EXI[0] = 2; d(EXI[0]);
  chan = 1; sel(1); imm(0xF4000000, 3, 1); sel(0); d(status()); readback(0x4000, 0x2000, 1);
}
static void expansion(void) {
  for (int i = 0; i < 15; i++) d(EXI[i]);
  EXI[0] = 0xFFFFFFFF & ~0x380; d(EXI[0]); EXI[5] = 0xFFFFFFFF & ~0x380; d(EXI[5]); EXI[10] = 0xFFFFFFFF & ~0x380; d(EXI[10]);
  EXI[0] = 0; EXI[5] = 0; EXI[10] = 0; d(PI[0] & 0x10);
  chip(0, 0x40); chip(0x1AFF00 << 6, 0x4000); chip(0x1FCF00 << 6, 0xC00); chip(0x1FFFF0 << 6, 8);
  chip(0x20000100 + (4 << 6), 16); chip(0x20000100 + (0x20 << 6), 9);
  chan = 0; sel(2); imm(0xA0000100 + (0x30 << 6), 4, 1); imm(0x11223344, 4, 1); imm(0x55660000, 2, 1); sel(0);
  chip(0x20000100 + (4 << 6), 16); chip(0x20010000, 2); chip(0x21000800, 2); chip(0x30000000, 1);
  chan = 0; sel(2); imm(0x20000100, 4, 1); d(imm(0x12345678, 4, 2)); d(EXI[3]); sel(0);
  for (chan = 0; chan < 3; chan++) { sel(4); d(imm(0x12345678, 4, 0)); d(EXI[chan * 5]); d(EXI[chan * 5 + 3]); sel(0); }
  chan = 2; sel(1); d(imm(0x12345678, 4, 0)); sel(0);
  cards();
}

// ---- Serial ----
static void si_regs(void) { for (int i = 0; i < 16; i++) { u32 v = SI[i]; d(v); } }
static void command(u32 ch, u32 cmd, u32 out, u32 in) {
  for (int i = 0; i < 4; i++) SI[32 + i] = 0;
  SI[32] = cmd; SI[13] = 0x80000000 | out << 16 | in << 8 | ch << 1 | 1;
  u32 at = tb(); while ((SI[13] & 1) && tb() - at < 100000);
  d(SI[13]); d(SI[14]); d(SI[32]); d(SI[33]); d(SI[34]);
}
static void serial(void) {
  SI[14] = 0x0F0F0F0F; SI[12] = 0; wait(2000000);
  SI[14] = 0x0F0F0F0F; si_regs(); si_regs();
  for (u32 ch = 0; ch < 4; ch++) {
    command(ch, 0, 1, 3); command(ch, 0x41000000, 1, 10); command(ch, 0x42000000, 3, 10); command(ch, 0x40030000, 3, 8);
    SI[14] = 0x0F0F0F0F;
  }
  for (u32 mode = 0; mode < 9; mode++) {
    SI[12] = 0; for (u32 ch = 0; ch < 4; ch++) SI[ch * 3] = 0x400000 | mode << 8; SI[14] = 0x80000000; d(SI[14] & 0x90101010);
    SI[12] = 0x00F70200 | 0xF0; wait(2000000);
    d(SI[1]); d(SI[2]); d(SI[4]); d(SI[5]);
  }
  // Read-status interrupt.
  SI[13] = 0x08000000; wait(2000000); d(PI[0] & 8); d(SI[13]); (void)SI[1]; d(PI[0] & 8); d(SI[13]);
  SI[13] = 0;
}

// ---- Video ----
static u32 fields(void) {
  // Durations between the two default display interrupts, and the beam position at each.
  for (int i = 0; i < 6; i++) {
    int k = 0x18 + (i & 1) * 2;
    VI[k] = VI[k] & 0x7FFF; u32 at = tb();
    while (!(VI[k] & 0x8000) && tb() - at < 4000000);
    u32 v = VI[0x16]; u32 h = VI[0x17]; u32 took = tb() - at;
    d(v); report("h", id - 1, h); t(took);
  }
  return 0;
}
static void video_regs(void) { for (int i = 0; i < 0x40; i++) if (i != 0x16 && i != 0x17) d(VI[i]); }
static void mode(u32 equ, u32 acv, u32 hlw, u32 prb1, u32 psb1, u32 prb2, u32 psb2, u32 dcr, u32 clk) {
  VI[0] = acv << 4 | equ; VI[2] = 0x4769; VI[3] = hlw;
  VI[6] = psb1; VI[7] = prb1; VI[8] = psb2; VI[9] = prb2; VI[1] = dcr; VI[0x36] = clk;
}
static void video(void) {
  video_regs(); fields();
  mode(6, 240, 429, 24, 3, 25, 2, 1, 0); fields();          // NTSC interlaced
  mode(6, 240, 429, 24, 4, 24, 4, 5, 0); fields();          // NTSC 240 lines
  mode(5, 287, 432, 35, 1, 36, 0, 0x101, 0); fields();      // PAL interlaced
  mode(12, 480, 429, 48, 6, 48, 6, 5, 1); fields();         // progressive
  mode(6, 240, 429, 24, 3, 25, 2, 1, 0);
  VI[0x1C] = 0x1000 | 100; VI[0x1D] = 1; VI[0x1E] = 0x1000 | 100; VI[0x1F] = 430;
  for (int i = 0; i < 4; i++) { int k = 0x1C + (i & 1) * 2; VI[k] = VI[k] & 0x7FFF; u32 at = tb(); while (!(VI[k] & 0x8000)); u32 a = tb() - at; d(VI[k]); t(a); d(PI[0] & 0x100); }
  VI[0x0E] = 0x1234; d(VI[0x0E]); VI[0x0E] = 0x8000 | 0x1234; d(VI[0x0E]); VI[0x0E] = 0;
  *(volatile u32 *)0xCC002030 = 0x12345678; d(*(volatile u32 *)0xCC002030); d(((volatile u8 *)0xCC002000)[0x30]); d(((volatile u8 *)0xCC002000)[0x33]);
  VI[1] = 3; d(VI[1]); video_regs();
}
void cmain(void) {
  uart("BENCH start");
  d(*(u32 *)0x800000CC); d(PI[0]); d(PI[0x2C / 4]);
  { u32 a = tb(); uart("how long does it take to print this line of text?"); u32 b = tb(); d(0); t(b - a); }
  video(); serial(); expansion();
  uart("BENCH end");
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
