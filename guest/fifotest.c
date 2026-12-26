// Exercises the graphics FIFO the way the SDK's GX library uses it: linked and unlinked FIFOs, watermark
// and breakpoint interrupts, draw sync tokens, draw done and abort. Prints results (`d`) and, in time base
// ticks or bursts, how far things got (`t`), for comparison with a reference emulator.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define PI ((volatile u32 *)0xCC003000)
#define CP ((volatile u16 *)0xCC000000)
#define PE ((volatile u16 *)0xCC001000)
#define PIPE8 (*(volatile u8 *)0xCC008000)
#define PIPE16 (*(volatile u16 *)0xCC008000)
#define PIPE32 (*(volatile u32 *)0xCC008000)
#define FIFO 0x00800000
#define OTHER 0x00900000
#define LIST ((volatile u32 *)0x80A00000)
#define READ 1
#define BPON 2
#define HIINT 4
#define LOINT 8
#define LINK 16
#define BPINT 32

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
static u32 seed = 0x13579BDF;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 tb(void) { u32 v; asm volatile("mftb %0" : "=r"(v)); return v; }
static void wait(u32 n) { u32 t = tb(); while (tb() - t < n); }
static u32 id;
static void d(u32 v) { report("d", id++, v); }
static void t(u32 v) { report("t", id - 1, v); }

// ---- FIFO registers ----
static void cp32(int r, u32 v) { CP[r / 2] = v; CP[r / 2 + 1] = v >> 16; }
static u32 get32(int r) { u32 hi = CP[r / 2 + 1]; return hi << 16 | CP[r / 2]; }
static u32 dist(void) { return get32(0x30) >> 5; }
static void fifo(u32 base, u32 size, u32 rp, u32 wp, u32 n, u32 lo, u32 hi) {
  CP[1] = 0;
  cp32(0x20, base); cp32(0x24, base + size - 32); cp32(0x28, hi); cp32(0x2C, lo);
  cp32(0x30, n); cp32(0x34, wp); cp32(0x38, rp); cp32(0x3C, 0);
}
static void cpu_fifo(u32 base, u32 size, u32 wp) { PI[3] = base; PI[4] = base + size - 32; PI[5] = wp; }
static void start(u32 size, u32 lo, u32 hi) {
  PI[6] = 1; PI[6] = 0;
  fifo(FIFO, size, FIFO, FIFO, 0, lo, hi); cpu_fifo(FIFO, size, FIFO);
}
// Eight stores in a row, like GXFlush: Dolphin's translator forwards a burst when it has seen 32 bytes in one block.
static void nops(u32 bursts) {
  while (bursts--) { PIPE32 = 0; PIPE32 = 0; PIPE32 = 0; PIPE32 = 0; PIPE32 = 0; PIPE32 = 0; PIPE32 = 0; PIPE32 = 0; }
}
static void bp(u32 v) { PIPE8 = 0x61; PIPE32 = v; }
static void call(u32 n) { PIPE8 = 0x40; PIPE32 = (u32)LIST & 0x03FFFFFF; PIPE32 = n; }
static void idle(void) { u32 at = tb(); while ((CP[0] & 12) != 12 && tb() - at < 4000000); }
static void state(void) { d(CP[0]); d(get32(0x34)); t(dist()); d(PI[0] & 0xF00); d(CP[1]); }

// ---- Interrupts ----
static volatile u32 full, odd, seen, lows, highs, breaks, tokens, dones, last;
static struct { u32 what, at, far; } events[64];
static volatile u32 began;
static void event(u32 what) { if (seen < 64) { events[seen].what = what; events[seen].at = tb() - began; events[seen].far = dist(); } seen++; }
void handler(void) {
  u32 why = PI[0] & PI[1];
  if (why & 0x800) {
    u32 s = CP[0], c = CP[1];
    if ((c & LOINT) && (s & 2)) { event(0x20000 | s); lows++; full = 0; CP[2] = 3; CP[1] = (c & ~LOINT) | HIINT; }
    else if ((c & HIINT) && (s & 1)) { event(0x10000 | s); highs++; full = 1; CP[1] = (c & ~HIINT) | LOINT; CP[2] = 1; }
    else if ((c & BPINT) && (s & 16)) { event(0x30000 | s); breaks++; CP[1] = c & ~BPINT; }
    else odd++; // reading the status gave the GPU time, and what raised this is over; how often depends on a few cycles
  }
  if (why & 0x200) { last = PE[7]; event(0x50000 | last); tokens++; PE[5] = PE[5] | 4; }
  if (why & 0x400) { event(0x60000); dones++; PE[5] = PE[5] | 8; }
}
asm("stub: mtsprg 0,3\n mfsrr0 3\n mtsprg 1,3\n mfsrr1 3\n mtsprg 2,3\n lis 3,irq@h\n ori 3,3,irq@l\n mtsrr0 3\n mfmsr 3\n ori 3,3,0x30\n mtsrr1 3\n rfi\n"
    "irq: mfsprg 3,0\n stwu 1,-192(1)\n stw 0,8(1)\n stmw 3,12(1)\n mflr 3\n stw 3,144(1)\n mfctr 3\n stw 3,148(1)\n mfcr 3\n stw 3,152(1)\n mfxer 3\n stw 3,156(1)\n"
    " mfsprg 3,1\n stw 3,160(1)\n mfsprg 3,2\n stw 3,164(1)\n bl handler\n"
    " lwz 3,144(1)\n mtlr 3\n lwz 3,148(1)\n mtctr 3\n lwz 3,152(1)\n mtcr 3\n lwz 3,156(1)\n mtxer 3\n lwz 3,160(1)\n mtsrr0 3\n lwz 3,164(1)\n mtsrr1 3\n lwz 0,8(1)\n lmw 3,12(1)\n addi 1,1,192\n rfi\n");
extern u32 stub[];
static void enable(int on) { u32 m; asm volatile("mfmsr %0" : "=r"(m)); m = on ? m | 0x8000 : m & ~0x8000; asm volatile("mtmsr %0; isync" : : "r"(m) : "memory"); }
static void begin(u32 mask) { odd = seen = lows = highs = breaks = tokens = dones = full = 0; PE[5] = 15; began = tb(); PI[1] = mask; enable(1); }
static void end(void) {
  enable(0); PI[1] = 0;
  d(seen); d(lows); d(highs); d(breaks); d(tokens); d(dones); d(last); t(odd);
  // Room for as many events as fit, so that one more or fewer doesn't renumber the rest.
  u32 next = id + 128;
  for (u32 i = 0; i < seen && i < 64; i++) { d(events[i].what); t(events[i].at); d(0); t(events[i].far); }
  id = next;
}

// ---- Tests ----
static void registers(void) {
  PI[6] = 1;
  for (int k = 0; k < 2; k++) {
    for (int r = 1; r < 0x40; r++) if (r != 1) CP[r] = k ? 0x5AA5 : 0xFFFF;
    for (int r = 1; r < 0x40; r++) if (r < 8 || (r > 15 && r < 0x33)) d(CP[r]);
    PE[0] = PE[1] = PE[2] = PE[3] = PE[4] = k ? 0x5AA5 : 0xFFFF; PE[7] = 0x1234;
    for (int r = 0; r < 8; r++) if (r != 6) d(PE[r]);
    for (int r = 3; r < 13; r++) if (r != 6 && r != 9) PI[r] = k ? 0x5AA5A55A : 0xFFFFFFFF;
    for (int r = 1; r < 13; r++) if (r != 6) d(PI[r]);
  }
  PI[9] = 5; d(PI[9]); PI[9] = 3; d(PI[9]); PI[9] = 7; d(PI[9]);
  CP[1] = 0xFFEE; d(CP[1]); CP[1] = 0;
  PI[6] = 1;
  for (int r = 0; r < 0x20; r++) if (r < 8 || r > 15) d(CP[r]);
}
// The FIFO fills while reading is off, then drains.
static void drain(void) {
  for (int k = 0; k < 4; k++) {
    start(0x4000, 0x400 << k, 0x1000);
    CP[1] = LINK; nops(20 << k); state();
    u32 a = tb(); CP[1] = LINK | READ; state(); wait(200); state(); idle(); t(tb() - a); state();
    d(get32(0x38)); d(PI[5]);
    CP[1] = LINK;
  }
}
static void breakpoint(void) {
  for (int k = 0; k < 6; k++) {
    start(0x2000, 0, 0x2000); CP[1] = LINK; nops(64);
    u32 at = FIFO + (k == 5 ? 0x1000 : k * 0x1E0); cp32(0x3C, at);
    CP[1] = LINK | READ | BPON; state();
    u32 a = tb(); while (!(CP[0] & 8) && tb() - a < 400000);
    t(tb() - a); state(); d(get32(0x38));
    nops(3); state();
    cp32(0x3C, FIFO + 0x860); state(); wait(4000); state(); d(get32(0x38));
    CP[1] = LINK | READ; state(); idle(); state(); d(get32(0x38));
    CP[1] = LINK;
  }
  // With its interrupt, as GXSetBreakPt uses it.
  start(0x2000, 0, 0x2000); CP[1] = LINK; nops(100); cp32(0x3C, FIFO + 0x400);
  begin(0x800); CP[1] = LINK | READ | BPON | BPINT; wait(20000); state(); CP[1] = LINK | READ; wait(20000); state(); end();
}
// A writer that the high watermark stops and the low one restarts.
static void watermarks(void) {
  for (int k = 0; k < 6; k++) {
    u32 size = k < 3 ? 0x4000 : 0x8000;
    start(size, 0x800 << (k & 1), size - 0x1000 - (k << 9));
    begin(0x800); CP[1] = LINK | READ | HIINT;
    u32 polls = 0;
    for (int i = 0; i < 400; i++) {
      if (k == 0) nops(4);
      else if (k < 4) { call(0x400 << k); nops(1); for (int j = 0; j < 23; j++) PIPE8 = 0; }
      else { for (int j = 0; j < 16; j++) { PIPE8 = 0x10; PIPE32 = 0x00070000; for (int m = 0; m < 8; m++) PIPE32 = 0; } nops(2 + (rnd() & 7)); }
      while (full) polls++;
    }
    enable(0); idle(); enable(1); d(CP[0]); d(get32(0x34)); d(get32(0x38)); d(PI[5]);
    end();
  }
}
static void sync(void) {
  start(0x4000, 0, 0x4000); CP[1] = LINK | READ;
  for (int k = 0; k < 8; k++) {
    begin(0x600); PE[5] = k == 7 ? 0 : 3;
    if (k & 1) call(0x2000);
    if (k == 2) { bp(0x47001111); bp(0x48002222); }
    if (k == 3) { bp(0x48003333); call(0x1000); bp(0x48004444); }
    if (k == 4) { bp(0x48005555); bp(0x47006666); }
    if (k == 5) { bp(0x45000002); call(0x800); bp(0x48007777); bp(0x45000002); }
    if (k == 6) { bp(0x45000001); bp(0x45000012); }
    bp(0x48000100 + k); bp(0x47000100 + k); if (k != 1) bp(0x45000002);
    nops(2);
    d(PE[7]); wait(30000); d(PE[7]); d(PE[5]); d(PI[0] & 0x600);
    end(); PE[5] = 12; d(PI[0] & 0x600);
  }
  // Tokens closer together than the interrupt they raise.
  begin(0x600); PE[5] = 3;
  for (int i = 0; i < 20; i++) { bp(0x48000200 + i); nops(1 + i / 2); }
  nops(2); wait(30000); d(PE[7]); end();
}
// GX's multi-buffered mode: the processor fills one FIFO while the GPU runs another.
static void buffers(void) {
  for (int k = 0; k < 6; k++) {
    u32 size = 0x1000, n = 0x280 * (k + 1);
    PI[6] = 1; PI[6] = 0;
    cpu_fifo(FIFO, size, FIFO + (k & 1 ? 0xC00 : 0));
    CP[1] = 0;
    for (int j = 0; j < 27; j++) PIPE8 = 0;
    bp(0x48000300 + k); nops(n / 32 - 1);
        u32 wp = PI[5]; d(wp); d(PI[0] & 0xF00);
    cpu_fifo(OTHER, size, OTHER); nops(3); d(PI[5]);
    fifo(FIFO, size, FIFO + (k & 1 ? 0xC00 : 0), wp, n, 0x100, 0x800); cp32(0x3C, wp);
    begin(0xA00); PE[5] = 1; CP[1] = READ | (k & 2 ? BPON | BPINT : 0);
    nops(5); state(); u32 a = tb(); idle(); t(tb() - a); wait(2000); state(); d(PE[7]); d(PI[5]); d(get32(0x38)); end(); CP[1] = 0;
  }
}
static void abort(void) {
  for (int k = 0; k < 4; k++) {
    start(0x4000, 0x200, 0x1000); CP[1] = LINK | READ | HIINT | LOINT; call(0x8000); nops(70 + k); for (int i = 0; i < k * 3; i++) PIPE8 = 0x99;
    state(); PI[6] = 1; state(); d(get32(0x28)); d(get32(0x2C)); d(get32(0x38)); PI[6] = 0;
    wait(3000); state(); d(get32(0x30));
    begin(0x200); PE[5] = 1; start(0x4000, 0, 0x4000); CP[1] = LINK | READ; for (int j = 0; j < 27; j++) PIPE8 = 0;
    bp(0x48000400 + k); nops(1);
    wait(20000); state(); end();
  }
}
static void chaos(void) {
  start(0x4000, 0x800, 0x2800); begin(0xE00); PE[5] = 3; CP[1] = LINK | READ | HIINT;
  u32 h = 0;
  for (int i = 0; i < 3000; i++) {
    while (full) h++;
    u32 r = rnd();
    switch (r & 15) {
      case 0: bp(0x48000000 | (i & 0xFFFF)); break;
      case 1: bp(0x45000002); break;
      case 2: call((r >> 8 & 31) << 7); break;
      case 3: case 4: nops(r >> 8 & 15); break;
      case 5: enable(0); CP[1] = CP[1] & ~READ; nops(1); CP[1] = CP[1] | READ; enable(1); break;
      case 6: wait(r >> 8 & 0xFF); break;
      case 7: PIPE8 = 0x08; PIPE8 = 0x50; PIPE32 = r; break;
      case 8: h ^= CP[0]; break;
      case 9: PIPE8 = 0x10; PIPE32 = (r >> 8 & 15) << 16; for (u32 j = 0; j <= (r >> 8 & 15); j++) PIPE32 = r; break;
      default: for (u32 j = 0; j < (r >> 8 & 31); j++) PIPE8 = 0; break;
    }
  }
  nops(2); idle(); wait(4000); d(CP[0]); d(get32(0x34)); d(get32(0x38)); d(PE[7]);
  enable(0); PI[1] = 0; d(PI[0] & 0xF00); t(tokens); t(dones); t(highs); t(lows); d(tokens > 100); d(highs == lows); d(highs > 3); d(PI[5]);
}
void cmain(void) {
  uart("BENCH start");
  for (int i = 0; i < 0x4000; i++) LIST[i] = 0;
  asm volatile("sync"); for (u32 p = 0; p < 0x10000; p += 32) asm volatile("dcbf 0,%0" : : "r"((u32)LIST + p));
  for (int i = 0; i < 12; i++) ((volatile u32 *)0x80000500)[i] = stub[i];
  asm volatile("dcbst 0,%0; dcbst 0,%1; sync; icbi 0,%0; icbi 0,%1; sync; isync" : : "r"(0x80000500), "r"(0x80000520));
  registers(); drain(); breakpoint(); watermarks(); sync(); buffers(); abort(); chaos();
  uart("BENCH end");
  PI[9] = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
