// Prints everything a program finds when it starts: registers, low memory and the state of the hardware
// that the boot ROM leaves. Built as a program and as a disc.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef unsigned long long u64;
#define EXI ((volatile u32 *)0xCC006800)
#define WORD(a) (*(volatile u32 *)(a))
#define HALF(a) (*(volatile u16 *)(a))
static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static u32 exi_get(void) { EXI[3] = (3 << 4) | 1; while (EXI[3] & 1); return EXI[4]; }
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
u32 regs[36];
#define SPR(n) ({ u32 v; asm volatile("mfspr %0," #n : "=r"(v)); v; })
void cmain(void) {
  uart("BENCH start");
  for (int i = 0; i < 36; i++) d(regs[i]); // r0-r31, MSR, CR, LR, CTR
  id = 0x40;
  d(SPR(1)); d(SPR(287)); d(SPR(1008)); d(SPR(1009)); d(SPR(920)); d(SPR(1017)); d(SPR(25)); d(SPR(272)); d(SPR(273)); d(SPR(274)); d(SPR(275));
  d(SPR(528)); d(SPR(529)); d(SPR(530)); d(SPR(531)); d(SPR(532)); d(SPR(533)); d(SPR(534)); d(SPR(535));
  d(SPR(536)); d(SPR(537)); d(SPR(538)); d(SPR(539)); d(SPR(540)); d(SPR(541)); d(SPR(542)); d(SPR(543));
  for (int i = 0; i < 16; i++) d(({ u32 v; asm volatile("mfsr %0,0\n" : "=r"(v)); v; }));
  d(SPR(912)); d(SPR(919)); d(SPR(936)); d(SPR(952)); d(SPR(1019)); d(SPR(1010)); d(SPR(1013));
  // Low memory, where it isn't zero. Dolphin marks 0x80001804 for its homebrew exit hook; games don't look.
  id = 0x100;
  u32 n = 0;
  for (u32 a = 0x80000000; a < 0x80003100; a += 4) {
    if (a == 0x800030D8 || a == 0x800030DC || (a >> 3) == 0x80001804 >> 3 || a == 0x80001808 || !WORD(a)) continue;
    d(a); d(WORD(a)); n++;
  }
  id = 0x200; d(n);
  // The time the SDK starts from agrees with the clock chip.
  u64 t = (u64)WORD(0x800030D8) << 32 | WORD(0x800030DC);
  u32 secs = t / 40500000, bias;
  EXI[0] = (1 << 8) | (3 << 4); exi_imm(0x20000000, 4); u32 rtc = exi_get(); EXI[0] = 0;
  EXI[0] = (1 << 8) | (3 << 4); exi_imm(0x20000400, 4); bias = exi_get(); EXI[0] = 0;
  d(t % 40500000); d(rtc + bias - secs < 60); d(secs > 0x2F000000);
  // So does the time base, which is all that OSGetTime reads.
  u32 hi, lo;
  asm volatile("mftbu %0; mftb %1" : "=r"(hi), "=r"(lo));
  d((u32)(((u64)hi << 32 | lo) / 40500000) - secs < 60);
  // Hardware a game's first instructions look at.
  id = 0x300;
  for (u32 a = 0; a < 0x34; a += 4) if (a != 0x18) d(WORD(0xCC003000 + a));
  for (u32 a = 0; a < 0x28; a += 4) d(WORD(0xCC006000 + a));
  for (u32 a = 0; a < 0x3C; a += 4) d(WORD(0xCC006800 + a));
  for (u32 a = 0; a < 0x14; a += 2) d(HALF(0xCC004000 + a));
  for (u32 a = 0; a < 0x40; a += 2) if (a != 0x28 && a != 0x2A) d(HALF(0xCC005000 + a));
  for (u32 a = 0; a < 0x10; a += 4) d(WORD(0xCC006C00 + a));
  d(WORD(0xCC006430)); d(WORD(0xCC00643C)); // the two between depend on when the pads were last read
  d(HALF(0xCC00206C)); d(HALF(0xCC00206E)); d(HALF(0xCC002002));
  // Settings memory up to the memory card keys: checksums, language, flags.
  id = 0x400;
  EXI[0] = (1 << 8) | (3 << 4); exi_imm(0x20000100, 4);
  u32 set[5];
  for (int k = 0; k < 5; k++) set[k] = exi_get();
  EXI[0] = 0;
  for (int k = 0; k < 5; k++) d(set[k]);
  uart("BENCH end");
  WORD(0xCC003024) = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n mtsprg 0,3\n lis 3,regs@ha\n la 3,regs@l(3)\n stw 0,0(3)\n stw 1,4(3)\n stw 2,8(3)\n stmw 4,16(3)\n mfsprg 4,0\n stw 4,12(3)\n"
    " mfmsr 4\n stw 4,128(3)\n mfcr 4\n stw 4,132(3)\n mflr 4\n stw 4,136(3)\n mfctr 4\n stw 4,140(3)\n"
    " lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
