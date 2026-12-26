// Points the write-gather pipe at memory, as GXRedirectWriteGatherPipe does, and writes to it with every
// store there is. A write to WPAR must drop what a partly full pipe holds. Prints sums (`d`) of the memory.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define PI ((volatile u32 *)0xCC003000)
#define PIPE 0xCC008000
#define BUF ((u8 *)0x80800000)
#define LEN 0x400

static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static u32 id;
static void d(u32 v) {
  static char b[24]; int n = 0;
  const char *p = "BENCH d"; while (*p) b[n++] = *p++;
  for (int i = 12; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(id >> i) & 15];
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; id++; uart(b);
}
static u32 seed = 0x2468ACE1;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 sum(void) { u32 h = 0x811C9DC5; for (u32 i = 0; i < LEN; i++) h = (h ^ BUF[i]) * 16777619; return h; }

// One store of a random kind; returns its size.
static u32 store(void) {
  static u32 v[2] __attribute__((aligned(8)));
  v[0] = 0x3F800000 | rnd() >> 9; v[1] = 0x3F800000 | rnd() >> 9;
  switch (rnd() % 7) {
    case 0: *(volatile u8 *)PIPE = v[0]; return 1;
    case 1: *(volatile u16 *)PIPE = v[0]; return 2;
    case 2: *(volatile u32 *)PIPE = v[0]; return 4;
    case 3: asm volatile("lfs 1,0(%0)\n stfs 1,0(%1)" : : "b"(v), "b"(PIPE) : "fr1", "memory"); return 4;
    case 4: asm volatile("lfd 1,0(%0)\n stfd 1,0(%1)" : : "b"(v), "b"(PIPE) : "fr1", "memory"); return 8;
    case 5: asm volatile("psq_l 1,0(%0),0,0\n psq_st 1,0(%1),0,0" : : "b"(v), "b"(PIPE) : "fr1", "memory"); return 8;
    default: asm volatile("psq_l 1,0(%0),0,0\n psq_st 1,0(%1),1,0" : : "b"(v), "b"(PIPE) : "fr1", "memory"); return 4;
  }
}
static void aim(u32 at, u32 end) { PI[3] = (u32)BUF & 0x3FFFFFFF; PI[4] = end; PI[5] = at; asm volatile("sync"); }

void cmain(void) {
  uart("BENCH start");
  asm volatile("mtspr 912,%0" : : "r"(0));  // GQR0: floats
  asm volatile("mtspr 921,%0" : : "r"(0x0C008000));
  for (u32 k = 0; k < 40; k++) {
    for (u32 i = 0; i < LEN; i++) BUF[i] = 0xEE;
    for (u32 i = 0; i < LEN; i += 32) asm volatile("dcbf 0,%0" : : "r"(BUF + i));
    asm volatile("sync");
    // Even rounds never reach the end of the buffer; odd ones wrap around in it.
    u32 base = (u32)BUF & 0x3FFFFFFF, end = (k & 1) ? base + 0x60 : 0x04000000;
    aim(base, end);
    for (u32 n = 1 + rnd() % 60; n; n--) store();
    d(sum()); d(PI[5]);
    // What is left in the pipe must not turn up in front of the next thing written.
    u32 bne; asm volatile("mfspr %0,921" : "=r"(bne)); d(bne);
    asm volatile("mtspr 921,%0" : : "r"(0x0C008000));
    aim(base + 0x200, end + 0x200);
    for (u32 i = 0; i < 16; i++) *(volatile u32 *)PIPE = i * 0x01010101;
    d(sum()); d(PI[5]);
  }
  uart("BENCH end");
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
