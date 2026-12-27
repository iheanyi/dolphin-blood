// Talks to what is in the card slots and serial port 1: a Game Boy Advance cartridge in slot A, a microphone in slot
// B, the broadband adapter, with check_pe.py's server on the other end. A microphone in slot A is listened to, which
// only this emulator's tests do, as Dolphin would use a real one. Prints results (`d`) and durations (`t`).
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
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
static struct { u32 id, v; } queue[64];
static u32 held, queued;
static void d(u32 v) { if (held) { queue[queued].id = id++; queue[queued++].v = v; } else report("d", id++, v); }
static u32 seed = 12345;
static u32 rnd(void) { seed = seed * 1103515245 + 12345; return seed >> 8 ^ seed << 13; }

// ---- One transfer after another, on a channel's device
static u32 ch, cs;
static void on(u32 c, u32 s) { ch = c * 5; cs = s; held = 1; EXI[ch] = s << 7 | 5 << 4; }
static void off(void) { EXI[ch] = 5 << 4; held = 0; for (u32 i = 0; i < queued; i++) report("d", queue[i].id, queue[i].v); queued = 0; }
static void put(u32 v, int n) { EXI[ch + 4] = v; EXI[ch + 3] = (n - 1) << 4 | 1 << 2 | 1; while (EXI[ch + 3] & 1); }
static u32 take(int n) { EXI[ch + 4] = 0; EXI[ch + 3] = (n - 1) << 4 | 1; while (EXI[ch + 3] & 1); return EXI[ch + 4]; }
static void dma(void *p, u32 n, u32 out) {
  for (u32 a = (u32)p & ~31; a < (u32)p + n; a += 32) asm volatile("dcbf 0,%0" : : "r"(a));
  asm volatile("sync");
  EXI[ch + 1] = (u32)p & 0x1FFFFFFF; EXI[ch + 2] = n; EXI[ch + 3] = out << 2 | 3; while (EXI[ch + 3] & 1);
}

// ---- The microphone
static void mic(void) {
  id = 0x1000;
  on(1, 1); put(0, 1); d(take(4)); d(take(4)); off();
  d(EXI[5] & ~0x70);
  for (int i = 0; i < 40; i++) {
    u32 v = rnd() & 0x7FFF;  // never listening
    on(1, 1); put(0x80000000 | v << 8, 3); off();
    on(1, 1); put(0x40000000, 1); d(take(i % 4 + 1)); off();
    on(1, 1); put(rnd() << 24 & 0x1F000000 | 0x01000000, 1); d(take(3)); off();
  }
}
static void listen(void) {
  static u8 b[128] __attribute__((aligned(32)));
  id = 0x1800;
  for (int k = 0; k < 6; k++) {
    u32 status = 0x8000 | (k % 3) << 13 | (k / 2) << 11, n = 32 << k % 3;
    EXI[0] = 2; on(0, 1); put(0x80000000 | status << 8, 3); off();
    u32 last = tb();
    for (int i = 0; i < 12; i++) {
      while (!(EXI[0] & 2));
      u32 now = tb(); if (i) report("t", id, now - last); last = now;
      EXI[0] = 2;
      on(0, 1); put(0x40000000, 1); d(take(2)); off();
      on(0, 1); put(0x20000000, 1);
      if (i & 1) dma(b, n, 0); else for (u32 j = 0; j < n; j += 4) *(u32 *)(b + j) = take(4);
      off();
      if (i & 1) for (u32 a = 0; a < 128; a += 32) asm volatile("dcbi 0,%0" : : "r"(b + a));
      for (u32 j = 0; j < n; j += 4) d(*(u32 *)(b + j));
    }
    on(0, 1); put(0x80000000, 3); off();
    wait(2000000);
  }
}

// ---- The cartridge
static void cart(void) {
  static const u32 list[] = {0xAE000000, 0xAE010000, 0xAE020000, 0xAE030000, 0xAE040000, 0xAE070000, 0xAE090000, 0xAE0A0000, 0xAE0B0000, 0xAE0C0000, 0xAE050000};
  id = 0x2000;
  d(EXI[0] & 0x1000);
  u32 sum = 0;
  for (int i = 0; i < 3000; i++) {
    u32 what = list[rnd() % 11];
    on(0, 1); put(what, 4); off();
    int bits = what == 0xAE0C0000 || what == 0xAE0B0000 ? rnd() % 90 : 1;
    for (int k = 0; k < bits; k++) {
      // As the game has it: the command, its address or bit, then the answer.
      if (k) { on(0, 1); put(what, 4); off(); }
      if (what != 0xAE0B0000 && rnd() % 8) { on(0, 1); put(rnd(), 4); if (rnd() & 1) put(0, 1); off(); }
      on(0, 1);
      for (int n = what == 0xAE030000 ? rnd() % 6 : 1; n >= 0; n--) {
        u32 v = take(rnd() % 8 ? 4 : 1);
        sum = (sum << 5 | sum >> 27) + v;
        if (i < 150 && k < 3) d(v);
      }
      off();
    }
    if (i % 50 == 0) d(sum);
  }
}

// ---- The broadband adapter
static u32 in(u32 reg, int n) { on(0, 4); put(0x80000000 | reg << 8, 4); u32 v = take(n); off(); return v >> (4 - n) * 8; }
static void set(u32 reg, u32 v, int n) { on(0, 4); put(0xC0000000 | reg << 8, 4); put(v << (4 - n) * 8, n); off(); }
static u32 exi_in(u32 reg, int n) { on(0, 4); put(reg << 24, 2); u32 v = take(n); off(); return v; }
static void exi_set(u32 reg, u32 v) { on(0, 4); put(0x40000000 | reg << 24, 2); put(v << 24, 1); off(); }
static u32 two(u32 reg) { return in(reg, 1) | in(reg + 1, 1) << 8; }
static void set_two(u32 reg, u32 v) { set(reg, v & 255, 1); set(reg + 1, v >> 8, 1); }

static u8 frame[2048] __attribute__((aligned(32))), pages[4096] __attribute__((aligned(32))), got[2048];
static u32 len, next, got_len;
static const u8 own[6] = {0, 9, 0xBF, 0x12, 0x34, 0x56};
static void byte(u32 v) { frame[len++] = v; }
static void be(u32 v, int n) { while (n--) byte(v >> n * 8); }
static void send(void) {
  on(0, 4); put(0xC0004800, 4);
  dma(frame, len & ~31, 1);
  for (u32 i = len & ~31; i < len; i += 4) {
    int n = len - i < 4 ? len - i : 4;
    put(*(u32 *)(frame + i), n);
  }
  off();
  set(0, 0x0C, 1);
}
// Waits for a packet, however long that takes. Made up MAC addresses are different every time.
static u32 receive(void) {
  while (two(0x16) == two(0x18)) wait(20000);
  u32 at = two(0x18), v = in(at << 8, 4), first = two(0x0A), last = two(0x1A);
  v = v >> 24 | v >> 8 & 0xFF00 | v << 8 & 0xFF0000 | v << 24;
  got_len = (v >> 12 & 0xFFF) - 4;
  for (u32 n = 0, p = at; n < got_len + 4 && n < 2048; n += 256) {
    on(0, 4); put(0x80000000 | p << 16, 4); dma(pages + n, 256, 0); off();
    p = p == last ? first : p + 1;
  }
  for (u32 a = 0; a < sizeof pages; a += 32) asm volatile("dcbi 0,%0" : : "r"(pages + a));
  for (u32 i = 0; i < got_len && i < 2040; i++) got[i] = pages[i + 4];
  set_two(0x18, v & 0xFFF);
  return v;
}
static void clear(void) { for (int i = 0; i < 3; i++) if (got[6] == 0 && got[7] == 9) got[9 + i] = 0; }
static void show(void) {
  u32 v = receive();
  clear();
  if (got[12] == 8 && got[13] == 6) for (int i = 0; i < 3; i++) got[25 + i] = 0;
  d(v); d(in(5, 1));
  u32 sum = 0;
  for (u32 i = 0; i < got_len; i++) sum = (sum << 5 | sum >> 27) + got[i];
  for (u32 i = 0; i < 64; i += 4) d(got[i] << 24 | got[i + 1] << 16 | got[i + 2] << 8 | got[i + 3]);
  d(sum);
}
static void ether(const u8 *to, u32 kind) { len = 0; for (int i = 0; i < 6; i++) byte(to[i]); for (int i = 0; i < 6; i++) byte(own[i]); be(kind, 2); }
static const u8 all[6] = {255, 255, 255, 255, 255, 255}, router[6] = {0, 9, 0xBF, 1, 2, 3};
static void arp(u32 ip, int part) {
  ether(all, 0x806);
  if (part) { len = 0; for (int i = 0; i < 6; i++) byte(own[i]); be(0x806, 2); } be(1, 2); be(0x800, 2); be(0x0604, 2); be(1, 2);
  for (int i = 0; i < 6; i++) byte(own[i]);
  be(0x7F000001, 4); be(0, 4); be(0, 2); be(ip, 4);
  while (len < 60 - part * 6) byte(0);
  send();
}
static void ip(const u8 *mac, u32 to, u32 protocol, u32 n) {
  ether(mac, 0x800); be(0x4500, 2); be(20 + n, 2); be(id, 2); be(0, 2); be(0x4000 | protocol, 2); be(0, 2); be(0x7F000001, 4); be(to, 4);
}
static void udp(u32 from, u32 to, const char *s, u32 n) {
  ip(router, 0x7F000001, 17, 8 + n); be(from, 2); be(to, 2); be(8 + n, 2); be(0, 2);
  for (u32 i = 0; i < n; i++) byte(s[i]);
  send();
}
static void dhcp(u32 kind) {
  ip(all, 0xFFFFFFFF, 17, 8 + 240 + 6); be(68, 2); be(67, 2); be(254, 2); be(0, 2);
  be(0x01010600, 4); be(0xABCD0000 | kind, 4); for (int i = 0; i < 20; i++) byte(0);
  for (int i = 0; i < 6; i++) byte(own[i]);
  for (int i = 0; i < 202; i++) byte(0);
  be(0x63825363, 4); byte(53); byte(1); byte(kind); byte(255); byte(0); byte(0);
  send();
}
static u32 seq, ack, port, dest;
static void tcp(u32 flags, const char *s, u32 n) {
  ip(router, 0x7F000001, 6, 20 + n); be(port, 2); be(dest, 2); be(seq, 4); be(ack, 4); be(0x5000 | flags, 2); be(4000, 2); be(0, 4);
  for (u32 i = 0; i < n; i++) byte(s[i]);
  send();
}
static u32 word(u32 at) { return got[at] << 24 | got[at + 1] << 16 | got[at + 2] << 8 | got[at + 3]; }
static u32 data(void) { return (got[16] << 8 | got[17]) - 40; }
static void open(u32 from, u32 to) { port = from; dest = to; seq = 1000 * from; ack = 0; tcp(2, 0, 0); seq++; }
// Everything until `n` bytes came, in whatever pieces, some of which can come twice.
static void stream(u32 n) {
  u32 sum = 0, have = 0;
  while (have < n) {
    receive();
    u32 more = data();
    if (!more) continue;
    if (word(38) == ack) { for (u32 i = 0; i < more; i++) sum = (sum << 5 | sum >> 27) + got[54 + i]; have += more; ack += more; }
    tcp(16, 0, 0);
  }
  d(have); d(sum);
}
static void again(u32 bp, u32 last) { set(0, 0, 1); set_two(0x0A, bp); set_two(0x16, bp); set_two(0x18, bp); set_two(0x1A, last); set(9, 0xFF, 1); set(0, 8, 1); }

#define SERVER 47001
static void net(void) {
  id = 0x3000;
  for (int i = 0; i < 10; i++) { if (i != 3) d(exi_in(i, 4)); d(exi_in(i, 1)); d(exi_in(i, 2)); }
  for (u32 r = 0; r < 0x100; r += 4) if (r != 0x20 && r != 0x24) d(in(r, 4));
  d(in(0x20, 3)); d(in(0x1100, 4)); d(in(0x2030, 2)); d(in(0x3000, 4));
  // Memory, over the end and round to the start.
  for (int i = 0; i < 40; i++) set((i < 20 ? 0x100 : 0x10D0) + i * 3, rnd(), i % 4 + 1);
  for (u32 r = 0x100; r < 0x180; r += 4) d(in(r, 4));
  for (u32 r = 0x10C0; r < 0x1140; r += 4) d(in(r, 4));
  on(0, 4); put(0x80100000, 4); dma(pages, 0x200, 0); off();
  for (u32 a = 0; a < 0x200; a += 32) asm volatile("dcbi 0,%0" : : "r"(pages + a));
  for (int i = 0; i < 128; i++) d(((u32 *)pages)[i]);
  set(0x3E, 5, 1); set(0x48, 0xFFFFFFFF, 4); set(0x48, 0xFFFF, 2); d(in(0x3E, 2));

  for (int i = 0; i < 6; i++) set(0x20 + i, own[i], 1);
  exi_set(2, 0xF8); set(8, 0x86, 1);
  set(0, 1, 1); again(1, 15);
  id = 0x4000;
  // The start of the first packet was written above.
  arp(0x7F000001, 1); wait(4000000); d(EXI[10] & 2); d(in(9, 1)); d(exi_in(3, 1)); show();
  EXI[10] = 2; d(EXI[10] & 2); set(9, 0xFF, 1); exi_set(3, 0xFF); d(EXI[10] & 2); d(in(9, 1)); d(exi_in(3, 1)); EXI[10] = 2; d(EXI[10] & 2);
  arp(0x7F000001, 0); show(); arp(0x7F000009, 0); show();
  dhcp(1); show(); dhcp(3); show();
  ip(all, 0xE0000001, 2, 8); be(0x1600FFFF, 4); be(0xE0000001, 4); while (len < 60) byte(0); send(); show();

  id = 0x5000;
  udp(5000, SERVER, "small", 5); show();
  udp(5000, SERVER, "a somewhat longer packet, which has more than sixty-four bytes in all of it", 75); show();
  udp(5001, SERVER, "other", 5); show();   // the answer is from another port
  udp(5000, SERVER, "calls", 5); show();   // it comes to a port that games open
  static char big[1400]; for (int i = 0; i < 1400; i++) big[i] = i * 7;
  udp(5000, SERVER, big, 1400); show();

  id = 0x6000;
  open(6000, SERVER); show(); ack = word(38) + 1; tcp(16, 0, 0);
  tcp(24, "hello", 5); show(); seq += 5; show(); ack += data(); tcp(16, 0, 0);
  tcp(24, "much!", 5); seq += 5; stream(5000);
  // Only a part of the next one is taken, so that the rest comes again.
  tcp(24, "piece", 5); show(); seq += 5; show(); u32 all_of = data(); ack += 100; tcp(16, 0, 0);
  do receive(); while (word(38) != ack || !data()); d(data()); d(word(54)); ack += all_of - 100; tcp(16, 0, 0);
  // Data that was sent before is only confirmed.
  seq -= 5; tcp(24, "again", 5); show(); seq += 5;
  tcp(24, "leave", 5); show(); seq += 5; show();
  id = 0x7000;
  open(6001, SERVER); show(); ack = word(38) + 1; tcp(16, 0, 0); tcp(17, 0, 0); show();
  open(6002, SERVER + 5); show();  // nobody there

  // A ring of three pages gets full, then the filter for addresses.
  again(1, 3);
  arp(0x7F000001, 0); arp(0x7F000001, 0); arp(0x7F000001, 0);
  while (!(in(9, 1) & 0x80)) wait(20000);
  d(in(9, 1)); d(in(5, 1)); d(two(0x16)); d(two(0x18));
  again(1, 15);
  for (int m = 0; m < 5; m++) {
    static const u8 modes[] = {0, 0, 0x10, 4, 1};
    set(1, modes[m], 1);
    for (int i = 0; i < 8; i++) set(0x26 + i, m == 1 ? 0x5A : 0, 1);
    for (int i = 0; i < 6; i++) {
      u8 to[6] = {1, 0, 0x5E, i, i * 37, i * 11};
      if (i == 5) for (int j = 0; j < 6; j++) to[j] = 255;
      ip(to, 0xE0000001, 2, 8); be(i, 4); be(0, 4); while (len < 60) byte(0); send();
      arp(0x7F000001, 0);
      u32 n = 0; do { receive(); n++; } while (got[12] != 8 || got[13] != 6);
      d(n);
    }
  }
  set(0, 0, 1); d(in(0, 1));
}

void cmain(void) {
  uart("BENCH start");
  on(0, 1); put(0, 1); u32 a = take(4); off();
  on(1, 1); put(0, 1); u32 b = take(4); off();
  on(0, 4); put(0, 2); u32 c = take(4); off();
  if (a == 0x000A0000) listen(); else if (a != 0xFFFFFFFF && EXI[0] & 0x1000) cart();
  if (b == 0x000A0000) mic();
  if (c == 0x04020200) net();
  uart("BENCH end");
  PI[9] = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
