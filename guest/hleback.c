// High-level sound must hand a program it doesn't know to the interpreter, and take the DSP back when a
// known one is loaded, by a reset or by that program itself. Dolphin can't do this, so the results are
// checked here: prints `BENCH ok` or what went wrong.
#define BACK
#include "hletest.c"
static u16 *code;
static void w(u32 v) { *code++ = v; }
static u32 mail(void) { for (u32 t = tb(); !(DSP[2] & 0x8000); ) if (tb() - t > 400000) return 0; u32 hi = DSP[2]; return hi << 16 | DSP[3]; }
static void expect(const char *what, u32 got, u32 want) {
  uart(got == want ? "BENCH ok" : "BENCH WRONG");
  if (got != want) report(what, 4, 0, got);
}
#define PROGRAM ((u16 *)0x81008000)
void back(void) {
  uart("BENCH start");
  // Says hello, waits for a mail, answers and copies a program over itself.
  code = PROGRAM;
  for (int i = 0; i < 16; i++) w(0x0021);
  w(0x16FC); w(0x8123); w(0x16FD); w(0x4567); w(0x16FB); w(1);
  u32 loop = code - PROGRAM;
  w(0x26FE); w(0x02C0); w(0x8000); w(0x029C); w(loop); w(0x26FF);
  w(0x16C9); w(2); w(0x16CD); w(0); w(0x16CE); w((u32)BLOB >> 16 & 0x7FFF); w(0x16CF); w((u32)BLOB & 0xFFFF); w(0x16CB); w(64);
  while (code < PROGRAM + 64) w(0x0021);
  for (int k = 0; k < 6; k++) {
    // k even: the program loads AX; odd: a reset does.
    DSP[5] = (DSP[5] & 0x800) | 1; while (DSP[5] & 1);
    expect("rom", mail(), 0x8071FEED);
    send(0x80F3A001); send((u32)PROGRAM & 0x01FFFFFF); send(0x80F3C002); send(0); send(0x80F3A002); send(128);
    send(0x80F3B002); send(0); send(0x80F3D001); send(0x10);
    expect("hello", mail(), 0x81234567);
    if (k & 1) boot(0x07F88145);
    else { blob(0x07F88145); send(0x80000000); expect("greeting", mail(), 0xDCD10000); }
    for (int i = 0; i < 20; i++) { ax_list(); send(0xCDD10003); }
  }
  // AX from here must be as good as any: both ways give the same sums.
  u32 sums[2];
  for (int k = 0; k < 2; k++) {
    DSP[5] = (DSP[5] & 0x800) | 1; while (DSP[5] & 1);
    if (k) boot(0x07F88145);
    else {
      mail(); send(0x80F3A001); send((u32)PROGRAM & 0x01FFFFFF); send(0x80F3C002); send(0); send(0x80F3A002); send(128);
      send(0x80F3B002); send(0); send(0x80F3D001); send(0x10); mail();
      blob(0x07F88145); send(0x80000000); mail();
    }
    sum = 0; seed = 99; for (int i = 0; i < 0x4000; i++) OUT[i] = 0;
    for (int i = 0; i < 50; i++) { ax_list(); send(0xCDD10003); }
    sums[k] = sum;
  }
  expect("sums", sums[0], sums[1]);
  uart("BENCH end");
  *(volatile u32 *)0xCC003024 = 0;
  for (;;);
}
