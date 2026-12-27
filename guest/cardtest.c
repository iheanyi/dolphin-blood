// Reads the memory card in slot A the way a game does, then makes, changes and deletes saves on it, for comparing
// folders used as cards. Prints results (`d`). Runs from a disc, whose saves are the ones it touches.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define BUF ((u8 *)0x80800000)
#define DIR ((u8 *)0x80900000)
#define BAT ((u8 *)0x80910000)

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
static u32 tb(void) { u32 v; asm volatile("mftb %0" : "=r"(v)); return v; }
static u32 sum(const u8 *p, u32 n) { u32 h = 0x811C9DC5; for (u32 i = 0; i < n; i++) h = (h ^ p[i]) * 16777619; return h; }
static u32 half(const u8 *p) { return p[0] << 8 | p[1]; }
static void put(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; }

static void sel(u32 dev) { EXI[0] = (dev << 7) | (3 << 4); }
static u32 imm(u32 v, int n, int kind) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (kind << 2) | 1; while (EXI[3] & 1); return EXI[4]; }
static void dma(u8 *p, u32 n, int kind) {
  EXI[0] = EXI[0] | 8; EXI[1] = (u32)p & 0x03FFFFFF; EXI[2] = n; EXI[3] = (kind << 2) | 3;
  u32 at = tb(); while (!(EXI[0] & 8) && tb() - at < 100000000);
}
static u32 address(u32 op, u32 a) { return op << 24 | (a >> 17 & 0x7F) << 16 | (a >> 9 & 0xFF) << 8 | (a >> 7 & 3); }
static void clear(void) { sel(1); imm(0x89000000, 1, 1); sel(0); }
static u32 slow; // interrupts that never came
static void finish(void) { u32 at = tb(); while (!(EXI[0] & 2) && tb() - at < 4000000); if (tb() - at >= 4000000) slow++; clear(); EXI[0] = EXI[0] | 2; }
static void cache(u8 *p, u32 n) { asm volatile("sync"); for (u32 i = 0; i < n; i += 32) asm volatile("dcbf 0,%0" : : "r"(p + i)); asm volatile("sync"); }

static void get(u32 a, u8 *p) {
  for (u32 at = 0; at < 0x2000; at += 0x200) {
    cache(p + at, 0x200);
    sel(1); imm(address(0x52, a + at), 4, 1); imm(0, 1, 1); imm(0, 4, 1); dma(p + at, 0x200, 0); sel(0);
  }
}
static void write(u32 a, u8 *p, int erase) {
  if (erase) { sel(1); imm(address(0xF1, a), 3, 1); sel(0); finish(); }
  cache(p, 0x2000);
  for (u32 at = 0; at < 0x2000; at += 128) { sel(1); imm(address(0xF2, a + at), 4, 1); imm(0, 1, 1); dma(p + at, 128, 1); sel(0); finish(); }
}

static void sums(u8 *p, u32 n, u8 *to) {
  u32 a = 0, b = 0;
  for (u32 i = 0; i < n; i += 2) { a += half(p + i); b += half(p + i) ^ 0xFFFF; }
  a &= 0xFFFF; b &= 0xFFFF; put(to, a == 0xFFFF ? 0 : a); put(to + 2, b == 0xFFFF ? 0 : b);
}
static u32 dirs, bats;
// Tables go over the older of their two copies, the block table first, as the SDK has it.
static void commit_bat(void) { put(BAT + 4, half(BAT + 4) + 1); sums(BAT + 4, 0x1FFC, BAT); write((3 + (++bats & 1)) * 0x2000, BAT, 1); }
static void commit_dir(void) { put(DIR + 0x1FFA, half(DIR + 0x1FFA) + 1); sums(DIR, 0x1FFC, DIR + 0x1FFC); write((1 + (++dirs & 1)) * 0x2000, DIR, 1); }

static int is(const u8 *e, const char *name) { for (e += 8; *name; name++, e++) if (*e != (u8)*name) return 0; return *e == 0; }
static u8 *find(const char *name) { for (u32 k = 0; k < 127; k++) if (DIR[k * 64] == 'D' && is(DIR + k * 64, name)) return DIR + k * 64; return 0; }
static void fill(u32 seed) { for (u32 i = 0; i < 0x2000; i++) { seed = seed * 0x41C64E6D + 0x3039; BUF[i] = seed >> 16; } }

static u8 *create(const char *name, u32 blocks) {
  u8 *e = DIR; while (e[0] != 0xFF) e += 64;
  for (int i = 0; i < 64; i++) e[i] = 0;
  for (int i = 0; i < 6; i++) e[i] = ((u8 *)0x80000000)[i];
  e[6] = 0xFF; for (int i = 0; name[i]; i++) e[8 + i] = name[i];
  u32 last = 0;
  for (u32 k = 5, n = 0; n < blocks; k++) if (half(BAT + k * 2) == 0) { if (n++) put(BAT + last * 2, k); else put(e + 0x36, k); last = k; }
  put(BAT + last * 2, 0xFFFF); put(BAT + 8, last); put(BAT + 6, half(BAT + 6) - blocks); put(e + 0x38, blocks); put(e + 0x3A, 0xFFFF);
  commit_bat(); commit_dir(); d(slow);
  return e;
}
static void data(u8 *e, u32 seed) { for (u32 b = half(e + 0x36); b != 0xFFFF; b = half(BAT + b * 2)) { fill(seed++); write(b * 0x2000, BUF, 1); } }
static void drop(u8 *e) {
  u32 b = half(e + 0x36), n = half(e + 0x38);
  for (int i = 0; i < 64; i++) e[i] = 0xFF;
  commit_dir();
  while (b != 0xFFFF) { u32 next = half(BAT + b * 2); put(BAT + b * 2, 0); b = next; }
  put(BAT + 6, half(BAT + 6) + n); commit_bat();
}
static void look(u32 at) {
  id = at;
  for (u32 b = 0; b < 5; b++) { get(b * 0x2000, BUF); d(sum(BUF, 0x2000)); }
  get(0x2000, DIR); get(0x6000, BAT); d(half(BAT + 6)); d(half(BAT + 8));
}
void cmain(void) {
  sel(1); imm(0, 2, 1); d(imm(0, 4, 0)); sel(0); clear(); sel(1); imm(0x81010000, 2, 1); sel(0);
  look(0x10);
  id = 0x100;
  for (u32 k = 0; k < 127; k++) {
    u8 *e = DIR + k * 64;
    if (e[0] == 0xFF) continue;
    d(sum(e, 64)); d(half(e + 0x36));
    for (u32 b = half(e + 0x36), n = 0; b != 0xFFFF && n < 8; b = half(BAT + b * 2), n++) { get(b * 0x2000, BUF); d(sum(BUF, 0x2000)); }
  }
  u8 *e = create("made", 3); data(e, 1);                        // a new save
  e = create("there", 1); data(e, 7);                           // whose file name is taken
  e = create("a/b:c", 2); data(e, 11);                          // whose file name isn't allowed
  create("empty", 1);                                           // that nothing is written to
  e = find("mine"); fill(99); write((half(BAT + half(e + 0x36) * 2)) * 0x2000, BUF, 1); d(slow); // one block of a save changes
  e = find("note"); e[0x2B] = 0x55; commit_dir(); d(slow); // or only its entry
  drop(find("old")); d(slow);
  look(0x800);
  id = 0x810;
  for (u32 k = 0; k < 127; k++) if (DIR[k * 64] != 0xFF) d(sum(DIR + k * 64, 64));
  uart("BENCH end");
  *(volatile u32 *)0xCC003024 = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
