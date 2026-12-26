// Drives the sound programs that high-level emulation of the DSP knows: random voices, command lists and
// effects, with checksums of the mails, the output and the parameter blocks written back.
//
// No sound program is in here. High-level emulation recognises them by a hash of their code and never runs
// them, so this boots 64 bytes of "halt" and filler whose last bytes are chosen to give the right hash.
// -DROUNDS=n sets the rounds per program; -DONLY=k prints every value of checksum k.
typedef unsigned int u32; typedef unsigned char u8; typedef unsigned short u16;
#define EXI ((volatile u32 *)0xCC006800)
#define DSP ((volatile u16 *)0xCC005000)
#define NOISE ((u16 *)0x81020000) // also the first 64 KiB of auxiliary memory
#define BLOB ((u8 *)0x81000000)
#define LIST ((u16 *)0x81001000)
#define MORE ((u16 *)0x81001800)
#define TABLE ((u32 *)0x81002000) // initial values of AX's buses
#define UPDATES ((u16 *)0x81003000)
#define VOICES ((u16 *)0x81010000)
#define ECHO ((u16 *)0x81030000)
#define DELAY ((u16 *)0x81040000)
#define IN ((u32 *)0x81050000)
#define OUT ((u32 *)0x81060000)
#define COUNT(a) (sizeof(a) / sizeof *(a))
#ifndef ROUNDS
#define ROUNDS 160
#endif
#ifndef ONLY
#define ONLY -1
#endif
#define GROUP 8

static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static void report(const char *tag, int digits, u32 id, u32 v) {
  static char b[64]; int n = 0;
  const char *p = "BENCH "; while (*p) b[n++] = *p++;
  while (*tag) b[n++] = *tag++;
  for (int i = digits * 4 - 4; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(id >> i) & 15];
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; uart(b);
}

static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 below(u32 n) { return (rnd() >> 7) % n; }
static u32 value(void) {
  switch (below(6)) {
  case 0: return below(4);
  case 1: return 0xFFFF - below(4);
  case 2: return 0x8000 - 1 + below(3);
  case 3: return below(256);
  default: return rnd() >> 9 & 0xFFFF;
  }
}
static u32 tb(void) { u32 v; asm volatile("mftb %0" : "=r"(v)); return v; }
static void wait(u32 n) { u32 t = tb(); while (tb() - t < n); }

// ---- Checksums ----
static u32 id, sum, items, group;
static const char *from = "v"; // what a value is, for -DONLY: the address of memory, or a mail
static void note(u32 v) {
  if (id == (u32)ONLY) report(from, 8, items, v);
  items++;
  sum = (sum ^ v) * 0x01000193 ^ sum >> 15;
}
static void notes(const void *p, u32 bytes) { const u32 *q = p; for (u32 i = 0; i < bytes / 4; i++) { if (id == (u32)ONLY) { items = (u32)(q + i); from = "m"; } note(q[i]); } from = "v"; }
static void finish(void) { report("d", 4, id++, sum); sum = items = group = 0; }
static void round_done(void) { if (++group == GROUP) finish(); }

// ---- Mail ----
static int quiet; // don't look at interrupts, which some programs repeat every millisecond
static void send(u32 m) { for (u32 t = tb(); (DSP[0] & 0x8000) && tb() - t < 100000;); DSP[0] = m >> 16; DSP[1] = m; }
static void interrupts(void) { u32 v = DSP[5]; if (!quiet) note(v & 0x80); DSP[5] = (v & 0x857) | 0x80; }
static void replies(void) {
  wait(400);
  interrupts();
  for (int i = 0; i < 40 && (DSP[2] & 0x8000); i++) {
    u32 hi = DSP[2]; note(hi << 16 | DSP[3]);
    wait(30);
    interrupts();
  }
}

static void blob(u32 hash) {
  for (int i = 0; i < 64; i++) BLOB[i] = i & 1 ? 0x21 : 0;
  BLOB[32] = BLOB[40] = BLOB[48] = BLOB[56] = 0;
  u32 h = 0;
  for (int i = 0; i < 64; i++) { h ^= BLOB[i]; h = h << 3 | h >> 29; }
  // A byte is rotated by 3 for itself and each one after it: by 0, 8, 16 and 24 for these.
  h ^= hash;
  BLOB[32] = h; BLOB[40] = h >> 8; BLOB[48] = h >> 16; BLOB[56] = h >> 24;
}
static void boot(u32 hash) {
  blob(hash);
  DSP[5] = (DSP[5] & 0x800) | 1; while (DSP[5] & 1);
  replies();
  send(0x80F3A001); send((u32)BLOB & 0x01FFFFFF);
  send(0x80F3C002); send(0);
  send(0x80F3A002); send(64);
  send(0x80F3B002); send(0);
  send(0x80F3D001); send(0x10);
  replies();
}
// The mails after CDD10001 that name the next program.
static void next(u32 hash) {
  blob(hash);
  send(0); send(0); send(0);
  send((u32)BLOB & 0x01FFFFFF); send(64); send(0); send(0x10);
  send(0); send(0); send(0);
  quiet++; wait(60000); quiet--;
  replies();
}

// ---- AX ----
static u16 *pb; static int old;
static void P(u32 k, u32 v) { if (old && k >= 93) { if (k < 97) return; k -= 4; } pb[k] = v; }
static void P2(u32 k, u32 v) { P(k, v >> 16); P(k + 1, v); }
static const u8 formats[] = {0x00, 0x00, 0x00, 0x0A, 0x0A, 0x19, 0x19, 0x05, 0x16, 0x1E, 0x2A};
static u32 ratio(void) { return below(6) ? below(0x28000) : below(3) ? 0x10000 : below(2) ? below(0x100000) : 0; }
static void ax_voice(int i, int n) {
  pb = VOICES + i * 128;
  for (int k = 0; k < 128; k++) pb[k] = value();
  P2(0, i + 1 < n ? (u32)(pb + 128) : 0);
  P(4, below(3)); P(5, below(4)); if (below(3)) P(6, rnd() >> 9);
  P(7, below(8) ? 1 : 0); P(8, below(3) == 0);
  // Changes during the 5 ms: volumes, mixer, ratio, playing, filter.
  static const u8 can[] = {6, 7, 9, 10, 11, 12, 13, 20, 26, 50, 51, 83, 84, 85, 93, 94, 95, 96};
  for (int k = 0; k < 5; k++) P(34 + k, below(4) ? 0 : below(7));
  u16 *u = UPDATES + i * 64;
  P2(39, (u32)u);
  for (int k = 0; k < 32; k++) {
    u32 to = can[below(old ? 14 : COUNT(can))];
    u[k * 2] = to; u[k * 2 + 1] = to == 7 ? below(4) != 0 : to == 83 ? below(4) : value();
  }
  u32 start = below(0x8000), len = 16 + below(below(2) ? 100 : 4000), at = start + below(len);
  P(55, below(3) != 0); P(56, formats[below(COUNT(formats))]);
  P2(57, start); P2(59, start + len); P2(61, at);
  P(79, below(2) ? 0x800 : value());
  P2(83, ratio());
}
static u16 *cmd;
static void C(u32 v) { *cmd++ = v; }
static void C2(u32 v) { C(v >> 16); C(v); }
static int calm; // a quiet list, for the compressor's release
static u32 in(void) { return (u32)(IN + below(calm ? 0xE00 : 0x3000)); }
static u32 out(int k) { return (u32)(OUT + k * 0x200); }
static void ax_list(void) {
  calm = below(3) == 0;
  int n = calm ? 0 : below(7), made = 1;
  for (int i = 0; i < n; i++) ax_voice(i, n);
  for (int i = 0; i < 27; i++) ((u16 *)TABLE)[i] = calm ? 0 : i % 3 == 0 && below(2) ? 0 - below(2) : value();
  if (below(3) == 0) for (int i = 0; i < 3; i++) TABLE[i] = 0;
  cmd = LIST;
  if (below(8)) { C(0); C2((u32)TABLE); }
  if (n) { C(2); C2((u32)VOICES); C(3); }
  for (int i = below(8), more = 0; i; i--) switch (below(old ? 12 : 13)) {
    case 0: C(1); C2(in()); C(value()); C(value()); C(value()); break;
    case 1: case 2: C(4 + below(2)); C2(below(4) ? out(made++) : 0); C2(in()); break;
    case 3: C(6); C2(out(made++)); break;
    case 4: C(7); C2(in()); break;
    case 5: C(8); for (int k = 0; k < 10; k++) C(rnd()); break;
    case 6: C(9); C2(in()); break;
    case 7: C(10 + below(3)); break;
    case 8: C(16); C2(out(made++)); C2(in()); break;
    case 9: C(17); C2(in()); break;
    case 10: C(19); C2(out(made)); C2(out(made + 1)); made += 2; C2(in()); C2(in()); C2(in()); C2(in()); break;
    case 11: if (!more++) { C(13); C2((u32)MORE); C(256); cmd = MORE; } break;
    case 12: C(18); C(below(3) ? below(0x8000) : 0); C(below(20)); C2((u32)NOISE + below(0x4000) * 2); break;
  }
  C(14); C2(out(0)); C2(out(made++));
  C(below(20) ? 15 : 0x7777);
  send(0xBABE0000 | 256); send((u32)LIST);
  replies();
  for (int i = 0; i < n; i++) notes(VOICES + i * 128, 244);
  notes(OUT, made * 0x800);
  for (int i = 0; i < made * 0x200; i++) OUT[i] = 0;
}
static void ax(u32 hash) {
  old = hash == 0x4E8A8B21;
  boot(hash);
  for (u32 i = 0; i < ROUNDS; i++) {
    ax_list();
    if (below(3)) send(0xCDD10003); else { send(0xCDD10000); replies(); }
    round_done();
  }
  if (group) finish();
}

// ---- Zelda ----
enum { LIGHT = 1, TINY = 2, FRAME = 4, NO_0D = 8, GBA = 16, ODD_0C = 32, WITH_0D = 64 };
static const struct { u32 hash, how; } zeldas[] = {
  {0x24B22038, LIGHT | TINY | NO_0D | ODD_0C}, {0x6BA3B3EA, LIGHT | NO_0D}, {0xDF059F68, LIGHT | NO_0D | GBA}, {0x4BE6A5CB, LIGHT | NO_0D | GBA},
  {0x42F64AC4, LIGHT | NO_0D | ODD_0C}, {0x267FD05A, FRAME | NO_0D}, {0x56D36052, FRAME | NO_0D}, {0x86840740, 0}, {0x2FCDF1EC, 0}, {0x6CA33A6D, WITH_0D}};
static u32 how; static u16 *vpb;
static void V(u32 k, u32 v) {
  if (how & TINY) {
    if (k >= 0x80) k -= 0x40; else if (k >= 0x58 && k < 0x68) k -= 0x28; else if (k >= 0x30 && k < 0x48) k -= 0x18; else if (k >= 0x18) return;
  }
  vpb[k] = v;
}
static void V2(u32 k, u32 v) { V(k, v >> 16); V(k + 1, v); }
static u32 buffer(void) {
  static const u16 ids[] = {0x0D00, 0x0D60, 0x0F40, 0x0CA0, 0x0E80, 0x0EE0, 0x0C00, 0x0C50, 0x0DC0, 0x0E20, 0x09A0, 0x0FA0, 0x0B00, 0, 0x1234, 0x0D00, 0x0D60};
  return ids[below(COUNT(ids))];
}
static void zelda_voice(int i) {
  static const u8 sources[] = {0, 1, 3, 4, 5, 5, 5, 7, 8, 8, 9, 9, 9, 9, 10, 11, 12, 16, 16, 16, 33, 33, 2};
  u32 size = how & TINY ? 0x80 : 0xC0, source = sources[below(COUNT(sources))];
  vpb = VOICES + i * size;
  for (u32 k = 0; k < size; k++) vpb[k] = value();
  V(0, below(10) != 0); V(1, below(12) == 0);
  V(2, below(4) ? below(0x2000) : rnd() >> 9);
  V(4, 1); V(6, below(12) == 0);
  for (int k = 0; k < 6; k++) V(8 + k * 4, buffer());
  V(0x2C, below(2)); V(0x30, below(0x1000)); V(0x32, below(17));
  V(0x80, source); V(0x81, below(2)); V(0x85, below(10) == 0);
  if (below(2)) V(0xA8, 0);
  u32 len = 17 + below(below(2) ? 100 : 5000);
  V2(0x8A, len); V2(0x88, below(len - 16)); V2(0x8C, below(0x8000)); V2(0x34, below(len));
  if ((source == 5 || source == 9) && below(4) == 0) { V(4, 0); V(0x32, below(24)); V2(0x3A, below(len)); V2(0x38, below(0x8000)); }
  if (source == 33) {
    V(0x34, below(len)); V2(0x3A, below(4) ? 1000000 : 0); // Dolphin's output is undefined in the frame where this runs out
   
    V2(0x88, (u32)(NOISE + below(0x4000))); V2(0x8C, (u32)(NOISE + below(0x4000)));
  }
}
static void order(const u32 *m, int n) {
  if (!(how & LIGHT)) send(n);
  for (int i = 0; i < n; i++) send(m[i]);
}
static void gba_block(void) { for (int i = 0; i < 4; i++) TABLE[i] = i == 3 ? below(0x40000) : i == 2 ? below(9) - 4 : i == 1 ? below(7) : rnd(); TABLE[4] = (u32)(TABLE + 8); }
static void zelda_setup(u32 voices) {
  // Random tables, now and then louder than real ones.
  u16 *t = (u16 *)IN; int loud = below(3) == 0;
  for (int i = 0; i < 0x2A0; i++) t[i] = loud ? value() : (int)(rnd() >> 9 & 0xFFFF) - 0x8000 >> 2;
  for (int k = 0; k < 4; k++) {
    u16 *e = ECHO + k * 16;
    for (int i = 0; i < 16; i++) e[i] = value();
    e[0] = below(4); e[1] = 1 + below(5);
    u32 a = (u32)(DELAY + k * 0x400); e[2] = a >> 16; e[3] = a;
    e[4] = buffer(); e[6] = buffer();
    if (!loud) for (int i = 8; i < 16; i++) e[i] = (int)(rnd() >> 9 & 0xFFFF) - 0x8000 >> 3;
  }
  u32 m[] = {0x81000000 | below(64) << 16 | voices, (u32)VOICES, (u32)t, (u32)(t + 0x280), below(6) ? (u32)ECHO : 0};
  order(m, 5); replies();
}
static void zelda(u32 hash, u32 h) {
  how = h;
  boot(hash);
  u32 voices = 0, size = how & TINY ? 0x100 : 0x180;
  for (int i = 0; i < 0x1000; i++) DELAY[i] = 0;
  for (u32 r = 0; r < ROUNDS; r++) {
    if (r % 20 == 0) {
      voices = below(5) ? 1 + below(40) : 0;
      zelda_setup(voices);
      for (u32 i = 0; i < voices; i++) zelda_voice(i);
    }
    for (u32 i = 0; i < voices; i++) if (below(8) == 0) zelda_voice(i);
    u32 other = below(12), m[5];
    if (other < 4) { static const u8 nop[] = {0, 10, 11, 15}; m[0] = 0x80000000 | nop[other] << 24 | below(128) << 16; order(m, 1); replies(); }
    if (other == 4 && !(how & LIGHT)) { m[0] = 0x83120000; order(m, 1); replies(); }
    if (other == 5 || other == 6) {
      m[0] = 0x8C340000; gba_block(); m[1] = how & GBA ? (u32)TABLE : rnd(); m[2] = rnd();
      order(m, how & GBA ? 2 : how & ODD_0C ? 3 : 1); replies();
      notes(TABLE, 64);
    }
    if (other == 7 && !(how & LIGHT)) { m[0] = 0x8D560000; m[1] = rnd() & 0x7FFFFFFF; order(m, how & NO_0D ? 1 : 2); replies(); }
    u32 frames = 1 + below(3);
    m[0] = 0x82000000 | frames << 16 | (below(3) ? below(0x2000) : value());
    m[1] = out(0); m[2] = out(1); m[3] = m[4] = 0;
    order(m, how & WITH_0D ? 5 : 3); replies();
    if (voices || how & LIGHT) for (u32 f = 0; f < (voices ? frames : 1); f++) {
      if (how & LIGHT) { send(0); replies(); continue; }
      if (how & FRAME) { send(0); send(rnd() | rnd()); send(rnd() | rnd()); replies(); continue; }
      for (u32 g = 0; g < voices; g += 16) { send(0); send(g << 12 | ((rnd() | rnd()) >> 9 & 0xFFFF)); replies(); }
    }
    if (!(how & LIGHT)) { send(0xCDD10003); replies(); }
    notes(VOICES, voices * size); notes(DELAY, 0x2000);
    notes(OUT, 0x1000); for (int i = 0; i < 0x400; i++) OUT[i] = 0;
    round_done();
  }
  if (group) finish();
}

// ---- Homebrew's programs ----
static u32 *voice;
static u32 where(void) { return (u32)NOISE + below(0x8000); }
static void asnd_voice(int older) {
  static const u8 steps[] = {1, 2, 2, 4};
  u32 f = below(8), at = below(8) ? where() : 0, at2 = below(3) ? where() : 0;
  if (older) f &= 3;
  voice[1] = below(6) ? 0 : below(3000);
  voice[2] = steps[f & 3] << 16 | f | (below(2) ? older ? 4 : 0x100 : 0) | (below(12) ? 0 : older ? 0x20 : 0x200);
  voice[3] = at & ~3; voice[4] = (at & ~3) + (1 + below(2000)) * 4;
  voice[5] = below(4) ? below(48001) : below(144000);
  voice[6] = rnd(); voice[7] = below(48000);
  voice[8] = below(2) ? below(256) << 16 | below(256) : rnd();
  voice[9] = at2 & ~3; voice[10] = at2 ? (at2 & ~3) + (1 + below(2000)) * 4 : 0; // else it would play low memory
  voice[11] = below(256) << 16 | below(256); voice[12] = rnd();
}
static void asnd(u32 hash, int older) {
  quiet = 1; boot(hash);
  for (u32 r = 0; r < ROUNDS / 2; r++) {
    int n = 1 + below(6);
    for (int i = 0; i < n; i++) {
      voice = (u32 *)VOICES + i * 16; voice[0] = out(0);
      if (r % 4 == 0 || below(4) == 0) asnd_voice(older);
      send(0x123); send((u32)voice); send(i ? 0x222 : below(5) ? 0x111 : 0x112); replies();
    }
    send(0x666); replies();
    if (below(5) == 0) { send(0x999); replies(); }
    if (below(5) == 0) { send(0x888); wait(100); u32 hi = DSP[2]; note(hi << 16 | DSP[3]); }
    notes(VOICES, 0x180); notes(OUT, 0x1000);
    round_done();
  }
  if (group) finish();
  quiet = 0; send(0x222); wait(60000); replies(); finish();
}
static void aesnd_voice(int older) {
  u32 start = below(0x6000), len = 16 + below(3000);
  voice[1] = below(10) ? start : 0; voice[2] = start + len; voice[3] = start + below(len);
  voice[4] = rnd(); voice[5] = value() << 16 | below(4); voice[6] = rnd(); voice[7] = rnd(); voice[8] = rnd();
  if (below(2)) voice[8] = below(257) << 16 | below(257);
  voice[9] = below(5) ? 0 : below(300);
  voice[10] = (below(10) ? 0x40000000 : 0) | (rnd() & 0x0F0FFF00) | below(older ? 4 : 8) | (below(10) ? 0 : older ? 4 : 8);
}
static void aesnd(u32 hash, int older) {
  quiet = 1; boot(hash);
  for (u32 r = 0; r < ROUNDS; r++) {
    int n = 1 + below(6);
    for (int i = 0; i < n; i++) {
      voice = (u32 *)VOICES + i * 16; voice[0] = out(0);
      if (r % 8 == 0 || below(6) == 0) aesnd_voice(older);
      send(0xFACE0080); send((u32)voice); send(i ? 0xFACE0020 : 0xFACE0010); replies();
    }
    send(0xFACE0100); replies();
    if (below(8) == 0) { send(0xFACEDEAD); replies(); }
    notes(VOICES, 0x180); notes(OUT, 0x200);
    round_done();
  }
  if (group) finish();
  quiet = 0; send(0xFACE0020); wait(60000); replies(); finish();
}

// ---- The small programs, and switching between two ----
static void small(void) {
  DSP[5] = 0x800; wait(400); DSP[5] = 0; wait(400); note(DSP[5]); replies(); finish();
  quiet = 1;
  boot(0x65D6CC6F); send(0xFF000000); send(0x80001000); replies(); finish();
  for (int i = 0; i < 64; i++) {
    boot(0xDD7E72D5); gba_block();
    send(0xABBA0000); send((u32)TABLE); replies(); notes(TABLE, 64);
    round_done();
  }
  static const struct { u32 main, how, other; } pairs[] = {
    {0x07F88145, 256, 0xDD7E72D5}, {0x3AD3B7AC, 256, 0x65D6CC6F}, {0x86840740, 0, 0xDD7E72D5}, {0x56D36052, FRAME | NO_0D, 0xDD7E72D5}};
  for (u32 k = 0; k < COUNT(pairs); k++) {
    how = pairs[k].how; old = 0;
    boot(pairs[k].main);
    for (int i = 0; i < 6; i++) {
      if (how == 256) ax_list();
      else { zelda_setup(0); u32 m[] = {0x82021000, out(0), out(1)}; order(m, 3); replies(); notes(OUT, 0x1000); }
      send(0xCDD10001); next(pairs[k].other);
      if (pairs[k].other == 0xDD7E72D5) { gba_block(); send(0xABBA0000); send((u32)TABLE); replies(); notes(TABLE, 64); send(0xCDD10001); next(pairs[k].main); }
      else { send(0xFF000000); replies(); boot(pairs[k].main); }
    }
    finish();
  }
  quiet = 0;
}

static void noise(void) {
  seed = 12345;
  for (int i = 0; i < 0x8000; i++) NOISE[i] = rnd() >> 8;
  // Input for the effect buses: mostly of ordinary size.
  for (int i = 0; i < 0x4000; i++) IN[i] = i & 0x1000 ? rnd() : (int)rnd() >> 14;
  *(volatile u32 *)0xCC005020 = (u32)NOISE & 0x01FFFFFF; *(volatile u32 *)0xCC005024 = 0; *(volatile u32 *)0xCC005028 = 0x10000;
  while (!(DSP[5] & 0x20));
  DSP[5] = 0x20;
}

#ifdef BACK
void back(void);
#endif
void cmain(void) {
  noise();
#ifdef BACK
  back();
#endif
  uart("BENCH start");
  small();
  static const u32 axs[] = {0x3AD3B7AC, 0x3DAF59B9, 0x4E8A8B21, 0x07F88145, 0xE2136399};
  for (u32 i = 0; i < COUNT(axs); i++) ax(axs[i]);
  static const u32 asnds[] = {0x8D69A19B, 0xCC2FD441, 0xA81582E2, 0xDBBEEB61, 0xBAD876EF, 0xFA9C576F, 0x614DD145, 0x5DBF8BF1, 0x373A950E};
  for (u32 i = 0; i < COUNT(asnds); i++) asnd(asnds[i], i < 2);
  static const u32 aesnds[] = {0x008366AF, 0x078066AB, 0x5AD4D933, 0x84C680A9, 0xA02A6131, 0x2E5E4100, 0x002E5E41};
  for (u32 i = 0; i < COUNT(aesnds); i++) aesnd(aesnds[i], i < 2);
  for (u32 i = 0; i < COUNT(zeldas); i++) zelda(zeldas[i].hash, zeldas[i].how);
  uart("BENCH end");
  *(volatile u32 *)0xCC003024 = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8070\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
