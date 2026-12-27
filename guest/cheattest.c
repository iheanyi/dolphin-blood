// What Action Replay and Gecko codes (cheattest.ini) do to a running program: words in memory they write, and
// functions whose instructions they replace.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define BUF ((volatile u32 *)0x80400000)
#define STUB ((volatile u32 *)0x80300000)
#define LINE (*(volatile u16 *)0xCC00202C)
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
  static char b[64]; int n = 0;
  const char *p = "BENCH d"; while (*p) b[n++] = *p++;
  for (int i = 12; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(id >> i) & 15];
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; uart(b); id++;
}
__attribute__((noinline)) static u32 call(int k, u32 x) { return ((u32 (*)(u32))(STUB + k * 8))(x); }
// Functions 32 bytes apart that add 1, 2, ... to their argument.
static void stubs(int first) {
  for (int k = first; k < 4; k++) {
    STUB[k * 8] = 0x38630000 | (k + 1); STUB[k * 8 + 1] = 0x60000000; STUB[k * 8 + 2] = 0x4E800020;
    asm volatile("dcbst 0,%0; sync; icbi 0,%0; sync; isync" : : "r"(STUB + k * 8));
  }
}
// Waits while calling all the functions, so that they are compiled when a code changes them.
__attribute__((noinline)) static void fields(int n) {
  u32 sum = 0;
  while (n--) {
    while (LINE < 100) for (int k = 0; k < 4; k++) sum = call(k, sum);
    while (LINE >= 100) for (int k = 0; k < 4; k++) sum = call(k, sum);
  }
  BUF[0x1000] = sum;
}
__attribute__((noinline)) static void work(void) {
  for (int i = 0; i < 0x100; i++) BUF[i] = 0x01010101u * (u32)i;
  BUF[0x80] = 0x80400300; BUF[0x81] = 3; BUF[0x82] = 0x3F800000; BUF[0x83] = 0; BUF[0x84] = 0x80400320; BUF[0x85] = 0x80400340;
  stubs(0);
  for (int round = 0; round < 4; round++) {
    fields(12);
    id = round << 12;
    for (int k = 0; k < 4; k++) d(call(k, 0x100));
    for (int i = 0; i < 0x100; i++) d(BUF[i]);
    // A game loads new code over the old. The last time it is only the function that a code finds through a
    // pointer, or the changes to the others would hide that this one was missed.
    stubs(round == 2 ? 3 : 0);
  }
}
void cmain(void) { uart("BENCH start"); work(); uart("BENCH end"); *(volatile u32 *)0xCC003024 = 0; for (;;); }
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stw 0,0(1)\n stwu 1,-32(1)\n bl cmain\n");
