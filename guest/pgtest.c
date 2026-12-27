// What the settings for particular games change: the bits of FPSCR about results (FPRF), the exceptions for dividing
// by zero (DivByZeroExceptions), and memory that patches write. Run as a disc of one game or another.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef unsigned long long u64;
#define EXI ((volatile u32 *)0xCC006800)
#define LINE (*(volatile u16 *)0xCC00202C)
#define MEM32(a) (*(volatile u32 *)(a))
static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; s[0] && s[1] && s[2] && s[3]; s += 4) exi_imm((u32)(u8)s[0] << 24 | (u8)s[1] << 16 | (u8)s[2] << 8 | (u8)s[3], 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static u32 id;
static void d(u32 v) {
  static char b[64]; int n = 0;
  const char *p = "BENCH d"; while (*p) b[n++] = *p++;
  for (int i = 12; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(id >> i) & 15];
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; uart(b); id++;
}
static u32 seed = 0x1357BDF9;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

// Counts program exceptions and goes on after the instruction. At 0x80002000: SRR0, SRR1, how many.
extern u32 handler[], handler_end[];
asm(".text\nhandler:\n mtsprg 0,3\n mtsprg 1,4\n li 3,0x2000\n mfsrr0 4\n stw 4,0(3)\n addi 4,4,4\n mtsrr0 4\n mfsrr1 4\n stw 4,4(3)\n"
    " lwz 4,8(3)\n addi 4,4,1\n stw 4,8(3)\n mfsprg 4,1\n mfsprg 3,0\n rfi\nhandler_end:\n");

// a, b, c and the old target as doubles or, for paired ones, pairs of singles; then the results: the target both
// ways, FPSCR and CR.
static struct { u64 fpscr, in[4]; u64 out, pair, status; u32 cr, pairs; } box;
extern u32 slot[];
void run(void *box);
asm(".text\nrun:\n lfd 0,0(3)\n mtfsf 0xFF,0\n lwz 4,68(3)\n cmpwi 4,0\n beq 1f\n"
    " psq_l 1,8(3),0,0\n psq_l 2,16(3),0,0\n psq_l 5,24(3),0,0\n psq_l 4,32(3),0,0\n b 2f\n"
    "1: lfd 1,8(3)\n lfd 2,16(3)\n lfd 5,24(3)\n lfd 4,32(3)\n b 2f\n"
    "2:\nslot: nop\n nop\n nop\n nop\n mffs 6\n stfd 4,40(3)\n psq_st 4,48(3),0,0\n stfd 6,56(3)\n mfcr 4\n stw 4,64(3)\n"
    " li 4,0\n stw 4,0x7FC(3)\n lfd 0,0x7F8(3)\n mtfsf 0xFF,0\n blr\n");
static void put_code(volatile u32 *p, u32 w) { *p = w; asm volatile("dcbst 0,%0; sync; icbi 0,%0; sync; isync" : : "r"(p)); }

static const u64 num[] = {0, 1ull << 63, 0x3FF0000000000000, 0xBFF0000000000000, 0x7FF0000000000000, 0xFFF0000000000000, 0x7FF8000000000000,
  0x7FF4000000000000, 0xFFF8000012345678, 0x0000000000000001, 0x800FFFFFFFFFFFFF, 0x3810000000000000, 0x380FFFFFE0000000, 0xB690000000000000,
  0x47EFFFFFE0000000, 0x7FEFFFFFFFFFFFFF, 0x400921FB54442D18, 0xC05EDD2F1A9FBE77, 0x47F0000000000000, 0x36A0000000000000};
static const u32 single[] = {0, 1u << 31, 0x3F800000, 0xBF800000, 0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC00000, 1, 0x807FFFFF, 0x00800000, 0x7F7FFFFF, 0x40490FDB, 0xC2F6E979};
#define A(op, x, t, a, b, c) ((u32)(op) << 26 | (t) << 21 | (a) << 16 | (b) << 11 | (c) << 6 | (x) << 1)
#define X(op, x, t, a, b) ((u32)(op) << 26 | (t) << 21 | (a) << 16 | (b) << 11 | (x) << 1)
static const u32 ops[] = {
  A(59, 18, 4, 1, 2, 0), A(59, 20, 4, 1, 2, 0), A(59, 21, 4, 1, 2, 0), A(59, 24, 4, 0, 2, 0), A(59, 25, 4, 1, 0, 5), A(59, 28, 4, 1, 2, 5), A(59, 29, 4, 1, 2, 5), A(59, 30, 4, 1, 2, 5), A(59, 31, 4, 1, 2, 5),
  A(63, 18, 4, 1, 2, 0), A(63, 20, 4, 1, 2, 0), A(63, 21, 4, 1, 2, 0), A(63, 26, 4, 0, 2, 0), A(63, 25, 4, 1, 0, 5), A(63, 28, 4, 1, 2, 5), A(63, 29, 4, 1, 2, 5), A(63, 30, 4, 1, 2, 5), A(63, 31, 4, 1, 2, 5),
  A(63, 23, 4, 1, 2, 5), X(63, 12, 4, 0, 2), X(63, 15, 4, 0, 2), X(63, 72, 4, 0, 2), X(63, 40, 4, 0, 2), X(63, 264, 4, 0, 2), X(63, 0, 0, 1, 2), X(63, 32, 4, 1, 2)};
static const u32 pairs[] = {
  A(4, 18, 4, 1, 2, 0), A(4, 20, 4, 1, 2, 0), A(4, 21, 4, 1, 2, 0), A(4, 24, 4, 0, 2, 0), A(4, 26, 4, 0, 2, 0), A(4, 25, 4, 1, 0, 5), A(4, 28, 4, 1, 2, 5), A(4, 29, 4, 1, 2, 5), A(4, 30, 4, 1, 2, 5), A(4, 31, 4, 1, 2, 5),
  A(4, 10, 4, 1, 2, 5), A(4, 11, 4, 1, 2, 5), A(4, 12, 4, 1, 0, 5), A(4, 13, 4, 1, 0, 5), A(4, 14, 4, 1, 2, 5), A(4, 15, 4, 1, 2, 5), A(4, 23, 4, 1, 2, 5), X(4, 528, 4, 1, 2), X(4, 72, 4, 0, 2), X(4, 0, 0, 1, 2), X(4, 96, 4, 1, 2)};
#define COUNT(a) (sizeof(a) / sizeof(*(a)))

static u32 hash; static int kept;
static u32 matters = ~0u; // the bits of FPSCR the settings of this game are about
static u32 plain(u32 v, u32 inf, u32 low) { return (v & 0x7FFFFFFF) > inf || (v & 0x7FFFFFFF) == inf && low ? 0x7FC00000 : v; }
static void mix(u32 v) { hash = (hash ^ v) * 16777619; }
// Runs `n` instructions with `fpscr` set before, and takes in what they leave. Of each it is known alone which failed.
static void one(const u32 *code, int n, u32 fpscr) {
  for (int k = 0; k < 4; k++) put_code(&slot[k], k < n ? code[k] : 0x60000000);
  box.fpscr = fpscr;
  MEM32(0x80002000) = 0; MEM32(0x80002004) = 0;
  run(&box);
  // Any NaN counts as any other, and of an integer only the low half matters.
  int whole = n == 1 && code[0] >> 26 == 63 && (code[0] >> 1 & 1023) == 15;
  mix(whole ? 0 : plain(box.out >> 32, 0x7FF00000, box.out)); mix((box.out >> 32 & 0x7FF00000) == 0x7FF00000 && !whole ? 0 : box.out);
  if (box.pairs) { mix(plain(box.pair >> 32, 0x7F800000, 0)); mix(plain(box.pair, 0x7F800000, 0)); }
  box.status &= matters; mix(box.status); mix(box.cr);
#ifdef RAW
  static char b[256]; int m = 0; const char *p = "RAW "; while (*p) b[m++] = *p++;
  u32 w[] = {id, code[0], n > 1 ? code[1] : 0, n > 1 ? code[2] : 0, n > 1 ? code[3] : 0, box.pairs, fpscr, box.in[0] >> 32, box.in[0], box.in[1] >> 32, box.in[1], box.in[2] >> 32, box.in[2], box.in[3] >> 32, box.in[3], box.out >> 32, box.out, box.pair >> 32, box.pair, box.status, box.cr, MEM32(0x80002000) ? MEM32(0x80002000) - (u32)slot : 1, MEM32(0x80002004), MEM32(0x80002008)};
  for (u32 q = 0; q < COUNT(w); q++) { for (int i = 28; i >= 0; i -= 4) b[m++] = "0123456789abcdef"[(w[q] >> i) & 15]; b[m++] = ' '; }
  b[m] = 0; uart(b);
#endif
  mix(MEM32(0x80002000) ? MEM32(0x80002000) - (u32)slot : 1); mix(MEM32(0x80002004)); mix(MEM32(0x80002008));
}
static void inputs(int paired) {
  box.pairs = paired;
  for (int k = 0; k < 4; k++) box.in[k] = paired ? (u64)single[rnd() % COUNT(single)] << 32 | single[rnd() % COUNT(single)] : num[rnd() % COUNT(num)];
}
static void floats(void) {
  // Which of the two settings are on? 1/0 and 1+1.
  static const u64 ask[] = {0x3FF0000000000000, 0};
  box.pairs = 0; box.in[0] = ask[0]; box.in[1] = ask[1];
  one(&ops[9], 1, 0);
  id = 0x7200; d(box.status & 0xFFFE0FFF);
  if (!(box.status >> 26 & 1)) matters &= ~0xE7F80700;
  box.in[1] = ask[0]; one(&ops[10], 1, 0);
  d(box.status);
  if (!(box.status >> 12 & 31)) matters &= ~0x1F000;
  // FE0 and FE1 in both states; VE and ZE too.
  static const u32 how[] = {0, 0x10, 0x80, 0x90};
  for (int m = 0; m < 2; m++) {
    u32 msr; asm volatile("mfmsr %0" : "=r"(msr));
    asm volatile("mtmsr %0; isync" : : "r"((msr & ~0x900) | (m ? 0x900 : 0)));
    for (int p = 0; p < 2; p++) for (u32 o = 0; o < (p ? COUNT(pairs) : COUNT(ops)); o++) for (u32 h = 0; h < COUNT(how); h++) {
      id = m << 15 | p << 14 | o << 4 | h; hash = 2166136261u;
      for (int k = 0; k < 24; k++) { inputs(p); one(p ? &pairs[o] : &ops[o], 1, how[h]); }
      d(hash);
      id = m << 15 | p << 14 | o << 4 | h | 8; d(box.status);
    }
    // Several in a row, which a translator may treat as one.
    for (int k = 0; k < 100; k++) {
      id = 0x3000 | m << 15 | k; hash = 2166136261u;
      for (int r = 0; r < 8; r++) {
        u32 code[4]; int p = rnd() & 1;
        for (int q = 0; q < 4; q++) {
          do code[q] = p ? pairs[rnd() % COUNT(pairs)] : ops[rnd() % COUNT(ops)]; while (code[q] == pairs[11]); // Dolphin's two ways differ about ps_sum1
        }
        inputs(p); one(code, 4, 0); // no traps: Dolphin's translator skips results it expects a later one to replace
      }
      d(hash);
    }
    asm volatile("mtmsr %0; isync" : : "r"(msr));
  }
}

// Where Dolphin's own patches for some games write, and ours in pgtest.ini.
static const u32 where[] = {0x80150E94, 0x800331BC, 0x800331FC, 0x806D0898, 0x800339E4, 0x8055ACBC, 0x8055AB54, 0x803CB228};
static void patches(void) {
  volatile u32 *b = (volatile u32 *)0x80400000;
  for (int k = 0; k < 16; k++) b[k] = 0x01010101u * k;
  for (u32 k = 0; k < COUNT(where); k++) MEM32(where[k]) = k == 5 ? 0x4BAA8445 : k * 0x01010101; // the sixth is what GHAE08's patch looks for
  for (int k = 0; k < 4; k++) { while (LINE < 100); while (LINE >= 100); }
  id = 0x7000; for (int k = 0; k < 16; k++) d(b[k]);
  id = 0x7100; for (u32 k = 0; k < COUNT(where); k++) d(MEM32(where[k]));
}
__attribute__((noinline)) static void work(void) {
  for (u32 k = 0; k < (u32)(handler_end - handler); k++) put_code(&((volatile u32 *)0x80000700)[k], handler[k]);
  asm volatile("mfmsr 3; ori 3,3,0x2000; mtmsr 3; isync; mfspr 3,920; oris 3,3,0xA000; mtspr 920,3; li 3,0; mtspr 912,3; isync" : : : "3");
  patches();
  floats();
}
void cmain(void) { uart("BENCH start"); work(); uart("BENCH end"); for (;;); }
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stw 0,0(1)\n stwu 1,-32(1)\n bl cmain\n");
