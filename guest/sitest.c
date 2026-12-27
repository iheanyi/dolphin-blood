// Talks to whatever is in the controller ports: every command with every length, the direct register, polling in
// every mode. What is there is asked for with the first command. Prints results (`d`) and durations (`t`).
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define SI ((volatile u32 *)0xCC006400)
#define PI ((volatile u32 *)0xCC003000)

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


// What is in a port: 0 a controller or nothing, 1 a keyboard, 2 a steering wheel, 5 a Game Boy (a port without an
// answer counts as one in port 1, whose Game Boy may still be on its way).
static u32 kinds[4];
#define KIND(ch) kinds[ch]
static u32 kind(u32 ch) {
  SI[32] = 0; SI[13] = 0x80000000 | 1 << 16 | 3 << 8 | ch << 1 | 1; while (SI[13] & 1);
  if (SI[13] & 0x20000000) return ch ? 0 : 5;
  u32 v = SI[32] >> 8; return v == 0x000400 ? 5 : v == 0x082000 ? 1 : v == 0x080000 ? 2 : 0;
}
static void command(u32 ch, u32 a, u32 b, u32 out, u32 in) {
  for (int i = 0; i < 4; i++) SI[32 + i] = 0;
  SI[32] = a; SI[33] = b; SI[14] = 0x0F0F0F0F; SI[13] = 0x80000000 | out << 16 | in << 8 | ch << 1 | 1;
  u32 at = tb(); while ((SI[13] & 1) && tb() - at < 200000);
  at = tb() - at;
  // When the Game Boy connects moves the polls of the other ports, which show here too.
  d(SI[13]); t(at); d(SI[14] & (KIND(0) == 5 ? 0xFF000000 : ~0)); for (int i = 0; i < 3; i++) d(SI[32 + i]);
}
static void poll(void) {
  SI[12] = 0x00F70200 | 0xF0; wait(2000000);
  for (int i = 0; i < 4; i++) { d(SI[i * 3 + 1]); d(SI[i * 3 + 2]); }
  d(SI[14]); d(SI[13]); SI[12] = 0;
}
static void devices(void) {
  SI[12] = 0; wait(2000000);
  for (u32 ch = 0; ch < 4; ch++) {
    id = ch * 0x100;
    // Only commands that get an answer: without one, Dolphin asks again and again and stands still.
    static const u32 list[][3] = {{0, 1, 3}, {0xFF000000, 1, 3}, {0x41000000, 1, 10}, {0x42000000, 3, 10}, {0x40030000, 3, 8}, {0, 1, 3}};
    for (int i = 0; i < (KIND(ch) == 1 ? 2 : 6); i++) command(ch, list[i][0], 0, list[i][1], list[i][2]);
  }
  id = 0x400; poll(); poll();
  for (u32 m = 0; m < 9; m++) {
    for (u32 ch = 0; ch < 4; ch++) SI[ch * 3] = 0x400000 | m << 8;
    SI[14] = 0x80000000; poll();
  }
  // The wheel's own command: on and off, with pulls; bits 8 to 15 are the mode as well. Keyboards take theirs.
  for (u32 m = 0; m < 4; m++) {
    static const u32 list[] = {0x300680, 0x300740, 0x300410, 0x300600};
    for (u32 ch = 0; ch < 4; ch++) SI[ch * 3] = KIND(ch) == 1 ? 0x540000 : KIND(ch) == 2 ? list[m] : 0x400600;
    SI[14] = 0x80000000; poll();
  }
  for (u32 ch = 0; ch < 4; ch++) if (KIND(ch) == 1) { command(ch, 0x54000000, 0, 3, 8); command(ch, 0x54000000, 0, 3, 8); }
}
static u32 ask(u32 a, u32 in) {
  SI[32] = a; SI[33] = 0; SI[13] = 0x80000000 | 1 << 16 | in << 8 | 1; while (SI[13] & 1);
  return SI[13] & 0x20000000 ? 0 : in == 5 ? SI[33] >> 24 : SI[32] >> 8;
}
static void gba(void) {
  SI[12] = 0;
  u32 seen = 0;
  // An answer that came too late is taken for the next one's, and so on for ever. Command 99 gets none, so it uses
  // one up.
  for (int i = 0; i < 900 && !seen; i++) {
    if (!ask(0, 3)) { wait(4000000); continue; }
    seen = ask(0x14000000, 5) == 0x38 && ask(0, 3) == 0x000428;
    if (!seen) ask(0x99000000, 1);
  }
  d(seen);
  for (int i = 0; i < 40; i++) {
    command(0, 0xFF000000, 0, 1, 3); command(0, 0, 0, 1, 3);
    command(0, 0x15000000 | i << 16 | 0x5566, 0x77000000, 5, 1); command(0, 0x14000000, 0, 1, 5);
  }
  poll();
}
void cmain(void) {
  uart("BENCH start");
  for (u32 ch = 0; ch < 4; ch++) kinds[ch] = kind(ch);
  if (KIND(0) == 5) gba(); else devices();
  uart("BENCH end");
  PI[9] = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
