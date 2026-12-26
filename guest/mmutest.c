// Exercises address translation and the processor's exceptions: special registers, stray accesses,
// BATs, page tables with demand paging, user mode, changed code. Prints results (`d`) for comparison
// with a reference emulator, which gives other results with and without its MMU option.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define PI ((volatile u32 *)0xCC003000)
#define PHYS(p) ((u32)(p) & 0x3FFFFFFF)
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
static void section(u32 n) { id = n << 8; }
static u32 seed = 0x1357BDF9;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

#define mfspr(n) ({ u32 v_; asm volatile("mfspr %0," #n : "=r"(v_)); v_; })
#define mtspr(n, v) asm volatile("mtspr " #n ",%0; isync" : : "r"(v))
#define mfsr(n) ({ u32 v_; asm volatile("mfsr %0," #n : "=r"(v_)); v_; })
#define mtsr(n, v) asm volatile("isync; mtsr " #n ",%0; isync" : : "r"(v))
static u32 mfmsr(void) { u32 v; asm volatile("mfmsr %0" : "=r"(v)); return v; }
static void mtmsr(u32 v) { asm volatile("mtmsr %0; isync" : : "r"(v) : "memory"); }
static void tlbie(u32 ea) { asm volatile("sync; tlbie %0; tlbsync; sync; isync" : : "r"(ea)); }
static void code_changed(volatile void *p) { asm volatile("dcbst 0,%0; sync; icbi 0,%0; sync; isync" : : "r"(p)); }

// ---- Exceptions ----
// SRR0, SRR1 and the vector of the exception being handled, at 0x80002000.
#define FRAME ((volatile u32 *)0x80002000)
static volatile u32 count, vec, dar, dsisr, srr0, srr1, history;
static volatile u32 resume;       // where to go on instead of after the instruction
static volatile u32 leave_user;   // return to supervisor mode
static int (*volatile pager)(u32 ea, int write);
void handler(void) {
  count++; srr0 = FRAME[0]; srr1 = FRAME[1]; vec = FRAME[2];
  dar = mfspr(19); dsisr = mfspr(18);
  u32 v[5] = {vec, srr0, srr1, vec == 0x300 || vec == 0x600 ? dar : 0, vec == 0x300 ? dsisr : 0};
  for (int k = 0; k < 5; k++) history = (history ^ v[k]) * 16777619;
  if (leave_user) FRAME[1] &= ~0x4000;
  if (vec == 0xF00) mtspr(952, 0);
  if (pager && (vec == 0x300 || vec == 0x400) && pager(vec == 0x300 ? dar : srr0, vec == 0x300 && (dsisr & 0x02000000))) return;
  if (resume) { FRAME[0] = resume; resume = 0; return; }
  if (vec < 0x900 && vec != 0x500) FRAME[0] += 4;
}
asm(".text\nexc_common:\n mfmsr 3\n ori 3,3,0x30\n mtsrr1 3\n lis 3,exc_mapped@h\n ori 3,3,exc_mapped@l\n mtsrr0 3\n rfi\n"
    "exc_mapped:\n lis 1,0x8078\n stw 0,-128(1)\n stw 2,-124(1)\n mfsprg 3,0\n stw 3,-120(1)\n mfsprg 3,1\n stw 3,-116(1)\n mfsprg 3,2\n stw 3,-112(1)\n"
    " stmw 4,-108(1)\n mflr 3\n stw 3,4(1)\n mfctr 3\n stw 3,8(1)\n mfxer 3\n stw 3,12(1)\n mr 31,1\n stwu 1,-256(1)\n bl handler\n mr 1,31\n"
    " lwz 3,4(1)\n mtlr 3\n lwz 3,8(1)\n mtctr 3\n lwz 3,12(1)\n mtxer 3\n lwz 3,-112(1)\n mtcr 3\n lwz 0,-128(1)\n lwz 2,-124(1)\n"
    " mfmsr 3\n li 4,0x30\n andc 3,3,4\n lwz 4,-120(1)\n mtsprg 0,4\n lwz 4,-116(1)\n mtsprg 1,4\n lmw 4,-108(1)\n mtsprg 2,3\n"
    " lis 3,0x8000\n ori 3,3,0x2000\n lwz 1,4(3)\n lwz 3,0(3)\n mtsrr0 3\n mtsrr1 1\n mfsprg 1,0\n mfsprg 3,1\n rfi\n");
extern u32 exc_common[];
static void vectors(void) {
  static const u16 at[] = {0x300, 0x400, 0x500, 0x600, 0x700, 0x800, 0x900, 0xC00, 0xF00};
  for (u32 k = 0; k < sizeof at / 2; k++) {
    volatile u32 *p = (volatile u32 *)(0x80000000 + at[k]);
    u32 code[] = {0x7C3043A6 /* mtsprg 0,r1 */, 0x7C7143A6 /* mtsprg 1,r3 */, 0x7C600026 /* mfcr r3 */, 0x7C7243A6 /* mtsprg 2,r3 */,
                  0x38202000 /* li r1,0x2000 */, 0x7C7A02A6 /* mfsrr0 r3 */, 0x90610000, 0x7C7B02A6 /* mfsrr1 r3 */, 0x90610004,
                  0x38600000 | at[k], 0x90610008, 0x48000002 | PHYS(exc_common)};
    for (u32 i = 0; i < sizeof code / 4; i++) p[i] = code[i];
    code_changed(p); code_changed(p + 8);
  }
}
static void clear(void) { count = vec = dar = dsisr = srr0 = srr1 = 0; history = 0x811C9DC5; mtspr(19, 0); mtspr(18, 0); }
static void show(void) { d(count << 16 | vec); d(srr0); d(srr1); d(dar); d(dsisr); clear(); }
// The pending error that some accesses leave in the processor interface.
static void bus_error(void) { d(PI[0] & 1); PI[0] = 1; }

// ---- One access of every kind ----
static double fkeep = 0;
static u32 rv, rb;
#define INT(name, ins, off) static void name(u32 ea) { u32 v = 0x11223344, b = ea - (off); asm volatile(ins : "+r"(v), "+b"(b) : : "memory", "cr0", "xer"); rv = v; rb = b - ea; }
// Emulators differ in what loading a denormal or a signalling NaN as a single gives, which isn't the point here.
static u32 bits(u32 hi) { u32 e = hi >> 20 & 0x7FF; return e < 0x381 || e == 0x7FF ? 0 : hi; }
#define FLT(name, ins, off) static void name(u32 ea) { u32 b = ea - (off); static double in = 1.75, out[2] __attribute__((aligned(16))); \
  asm volatile("lfd 1,0(%1)\n ps_merge00 1,1,1\n" ins "\n stfd 1,0(%2)\n ps_merge11 1,1,1\n stfd 1,8(%2)" : "+b"(b) : "b"(&in), "b"(out) : "memory", "fr1"); \
  rv = 0; for (int k = 0; k < 4; k += 2) rv = (rv * 31 + bits(((u32 *)out)[k])) * 31 + (bits(((u32 *)out)[k]) ? ((u32 *)out)[k + 1] : 0); rb = b - ea; }
INT(o_lwz, "lwz %0,0(%1)", 0) INT(o_lhz, "lhz %0,0(%1)", 0) INT(o_lha, "lha %0,0(%1)", 0) INT(o_lbz, "lbz %0,0(%1)", 0)
INT(o_lwzu, "lwzu %0,8(%1)", 8) INT(o_lhau, "lhau %0,8(%1)", 8) INT(o_lbzu, "lbzu %0,8(%1)", 8) INT(o_lwzx, "lwzx %0,0,%1", 0)
INT(o_lwbrx, "lwbrx %0,0,%1", 0) INT(o_lhbrx, "lhbrx %0,0,%1", 0) INT(o_lwarx, "lwarx %0,0,%1", 0)
INT(o_stw, "stw %0,0(%1)", 0) INT(o_sth, "sth %0,0(%1)", 0) INT(o_stb, "stb %0,0(%1)", 0) INT(o_stwu, "stwu %0,8(%1)", 8)
INT(o_sthu, "sthu %0,8(%1)", 8) INT(o_stbu, "stbu %0,8(%1)", 8) INT(o_stwx, "stwx %0,0,%1", 0) INT(o_stwbrx, "stwbrx %0,0,%1", 0)
INT(o_sthbrx, "sthbrx %0,0,%1", 0) INT(o_dcbz, "dcbz 0,%1", 0) INT(o_dcbf, "dcbf 0,%1", 0) INT(o_dcbst, "dcbst 0,%1", 0)
INT(o_dcbt, "dcbt 0,%1", 0) INT(o_icbi, "icbi 0,%1", 0)
INT(o_stwcx, "stwcx. %0,0,%1\n mfcr %0", 0)
FLT(o_lfs, "lfs 1,0(%0)", 0) FLT(o_lfd, "lfd 1,0(%0)", 0) FLT(o_lfsu, "lfsu 1,8(%0)", 8) FLT(o_lfdu, "lfdu 1,8(%0)", 8)
FLT(o_stfs, "stfs 1,0(%0)", 0) FLT(o_stfd, "stfd 1,0(%0)", 0) FLT(o_stfsu, "stfsu 1,8(%0)", 8) FLT(o_stfdu, "stfdu 1,8(%0)", 8)
FLT(o_stfiwx, "stfiwx 1,0,%0", 0)
FLT(o_psql, "psq_l 1,0(%0),0,0", 0) FLT(o_psql1, "psq_l 1,0(%0),1,0", 0) FLT(o_psqlu, "psq_lu 1,8(%0),0,0", 8) FLT(o_psqlb, "psq_l 1,0(%0),0,2", 0)
FLT(o_psqlh, "psq_l 1,0(%0),0,3", 0) FLT(o_psqst, "psq_st 1,0(%0),0,0", 0) FLT(o_psqstb, "psq_st 1,0(%0),0,2", 0) FLT(o_psqsth, "psq_st 1,0(%0),0,3", 0)
FLT(o_psqst1b, "psq_st 1,0(%0),1,2", 0) FLT(o_psqstu, "psq_stu 1,8(%0),0,0", 8)
#define MANY(name, ins) static void name(u32 ea) { u32 v = 7; static u32 r[8]; asm volatile( \
  "lis 24,24\n lis 25,25\n lis 26,26\n lis 27,27\n lis 28,28\n lis 29,29\n lis 30,30\n lis 31,31\n" ins "\n stmw 24,0(%1)" \
  : : "b"(ea), "b"(r) : "memory", "r24", "r25", "r26", "r27", "r28", "r29", "r30", "r31", "xer"); for (int k = 0; k < 8; k++) v = v * 31 + r[k]; rv = v; rb = 0; }
MANY(o_lmw, "lmw 24,0(%0)") MANY(o_stmw, "stmw 24,0(%0)") MANY(o_lswi, "lswi 24,%0,13") MANY(o_stswi, "stswi 24,%0,13")
typedef void (*op_fn)(u32);
static const op_fn ops[] = {o_lwz, o_lhz, o_lha, o_lbz, o_lwzu, o_lhau, o_lbzu, o_lwzx, o_lwbrx, o_lhbrx, o_lfs, o_lfd, o_lfsu, o_lfdu,
  o_psql, o_psql1, o_psqlu, o_psqlb, o_psqlh, o_lmw, o_lswi, o_stw, o_sth, o_stb, o_stwu, o_sthu, o_stbu, o_stwx, o_stwbrx, o_sthbrx, o_stfs,
  o_stfd, o_stfsu, o_stfdu, o_stfiwx, o_psqst, o_psqstb, o_psqsth, o_psqst1b, o_psqstu, o_stmw, o_stswi, o_dcbz};
#define OPS (sizeof ops / sizeof *ops)

static u32 sum(u32 at, u32 n) { u32 h = 0x811C9DC5; for (u32 k = 0; k < n; k += 4) h = (h ^ MEM32(at + k)) * 16777619; return h; }
// Not a NaN or a denormal if it is loaded as a single.
#define NUM(v) (((v) & 0xBFFFFFFF) | 0x20000000)
static void fill(u32 at, u32 n, u32 v) { for (u32 k = 0; k < n; k += 4) MEM32(at + k) = NUM(v + k * 0x01010101); }

// ---- Page tables: 64 KiB at 0xF00000, frames from 0xA00000 ----
#define TABLE 0x80F00000
#define FRAMES 0xA00000
static u32 pte_at(u32 vsid, u32 ea, int second) { u32 h = vsid ^ (ea >> 12 & 0xFFFF); if (second) h = ~h; return TABLE + ((h << 6) & 0xFFC0); }
static u32 map(u32 vsid, u32 ea, u32 pa, u32 wimg, int second, int slot) {
  u32 p = pte_at(vsid, ea, second) + slot * 8;
  MEM32(p) = 0; MEM32(p + 4) = (pa & 0xFFFFF000) | wimg << 3 | 2;
  MEM32(p) = 0x80000000 | vsid << 7 | second << 6 | (ea >> 22 & 63);
  return p;
}
static void paging(void) { for (u32 k = 0; k < 0x10000; k += 4) MEM32(TABLE + k) = 0; mtspr(25, 0x00F00000); for (u32 k = 0; k < 64; k++) tlbie(k << 12); }

// A site that sees every kind of memory.
static __attribute__((noinline)) u32 walk(u32 ea, u32 n, u32 step) {
  u32 h = 0;
  for (u32 k = 0; k < n; k++) { u32 a = ea + k * step; h = h * 33 + MEM32(a); MEM32(a) = NUM(h); h += *(volatile u8 *)(a + 5); *(volatile u16 *)(a + 10) = h; }
  return h;
}

// Demand paging: 48 pages of data share 16 frames.
#define VPAGES 48
#define VFRAMES 16
static u32 vbase, vsid, frame_of[VFRAMES], next_frame, pages_in;
static int page_in(u32 ea, int write) {
  u32 page = (ea - vbase) >> 12;
  if (page >= VPAGES) return 0;
  u32 f = next_frame++ % VFRAMES, pa = FRAMES + f * 0x1000;
  if (frame_of[f]) {
    u32 old = frame_of[f] - 1, oea = vbase + old * 0x1000;
    for (int s = 0; s < 2; s++) for (int k = 0; k < 8; k++) {
      u32 p = pte_at(vsid, oea, s) + k * 8;
      if (MEM32(p) != (0x80000000 | vsid << 7 | s << 6 | (oea >> 22 & 63))) continue;
      MEM32(p) = 0; tlbie(oea);
      if (MEM32(p + 4) & 0x80) for (u32 i = 0; i < 0x1000; i += 4) MEM32(0x80B00000 + old * 0x1000 + i) = MEM32(0x80000000 + pa + i);
    }
  }
  for (u32 i = 0; i < 0x1000; i += 4) MEM32(0x80000000 + pa + i) = MEM32(0x80B00000 + page * 0x1000 + i);
  frame_of[f] = page + 1;
  int second = page % 5 == 0;
  for (int k = 0; k < 8; k++) if (!(MEM32(pte_at(vsid, ea, second) + k * 8) >> 31)) { map(vsid, ea & ~0xFFF, pa, 0, second, k); pages_in++; return 1; }
  return 0;
}
static void stress(u32 base, u32 sid, u32 rounds, int faults) {
  vbase = base; vsid = sid; next_frame = pages_in = 0;
  paging();
  for (int k = 0; k < VFRAMES; k++) frame_of[k] = 0;
  for (u32 k = 0; k < VPAGES * 0x1000; k += 4) MEM32(0x80B00000 + k) = NUM(k * 0x9E3779B1);
  if (faults) pager = page_in; else for (u32 k = 0; k < VPAGES; k++) map(sid, base + k * 0x1000, 0xB00000 + k * 0x1000, 0, k % 5 == 0, 0);
  clear();
  u32 h = 0;
  for (u32 k = 0; k < rounds; k++) {
    u32 r = rnd(), at = base + r % (VPAGES * 0x1000 - 64);
    if (!(r >> 28)) at = (at & ~0xFFF) + 0xFF8 + (r >> 20 & 7);
    u32 op = rnd() % (OPS - 1);
    // Dolphin's interpreter, but not its translator, raises alignment exceptions for these.
    if ((op >= 10 && op < 20) || (op >= 30 && op < 41)) at &= ~3;
    ops[op](at);
    h = (h ^ rv ^ rb) * 16777619;
    if (k % 64 == 0) h = h * 31 + walk(base + (r % VPAGES) * 0x1000, 16, 0x7C);
    if (k % (rounds / 4) == rounds / 4 - 1) d(h);
  }
  // Read everything back through the pages.
  for (u32 k = 0; k < VPAGES * 0x1000; k += 4) h = (h ^ MEM32(base + k)) * 16777619;
  d(h); d(count); d(pages_in); d(history);
  pager = 0; clear();
}

static u32 user_ret;
static void in_user(void (*f)(void)) {
  // The system call at the end comes back in supervisor mode.
  mtmsr(mfmsr() | 0x4000);
  f();
  leave_user = 1;
  asm volatile("sc" : : : "memory");
  leave_user = 0;
}
#define PRIV(name, ins) static void name(void) { u32 v = 0x55; asm volatile(ins : "+r"(v) : : "memory", "lr", "ctr", "xer"); user_ret = v; }
PRIV(u_mfmsr, "mfmsr %0") PRIV(u_mtmsr, "mtmsr %0") PRIV(u_mfsr, "mfsr %0,3") PRIV(u_mtsr, "mtsr 3,%0") PRIV(u_hid0, "mfspr %0,1008")
PRIV(u_sprg, "mtspr 272,%0") PRIV(u_lr, "mtlr %0\n mflr %0") PRIV(u_ctr, "mtctr %0\n mfctr %0") PRIV(u_xer, "mtxer %0\n mfxer %0")
PRIV(u_tlbie, "tlbie %0") PRIV(u_rfi, "rfi") PRIV(u_dcbi, "lis %0,0x8070\n dcbi 0,%0") PRIV(u_dec, "mfdec %0")

static __attribute__((noinline)) u32 call(u32 at) { u32 r; asm volatile("mtctr %1\n bctrl\n mr %0,3" : "=r"(r) : "r"(at) : "ctr", "lr", "r3", "memory"); return r; }
static void put_code(u32 at, u32 v) { MEM32(at) = 0x38600000 | (v & 0x7FFF); MEM32(at + 4) = 0x4E800020; }

#define BACK(n, w) mtspr(n, w); d(mfspr(n))
void cmain(void) {
  clear();
  section(0x00);                  // what the machine starts with
  d(mfmsr()); d(mfspr(1008)); d(mfspr(1009)); d(mfspr(920)); d(mfspr(287)); d(mfspr(924)); d(mfspr(925)); d(mfspr(926)); d(mfspr(1017));
  d(mfspr(528)); d(mfspr(529)); d(mfspr(530)); d(mfspr(536)); d(mfspr(537)); d(mfspr(538)); d(mfspr(539)); d(mfspr(540)); d(mfspr(25));
  d(mfsr(0)); d(mfsr(8)); d(mfspr(952)); d(mfspr(956)); d(mfspr(1019)); d(mfspr(1020)); d(mfspr(921)); d(mfspr(922)); d(mfspr(923));
  mtmsr(0x2032 | 0x1000); vectors();
  section(0x01);                  // what special registers keep
  BACK(1009, 0xFFFFFFFF); BACK(1009, 0x80000000); BACK(287, 0x12345678); BACK(1017, 0x80000001); BACK(1017, 0);
  BACK(1010, 0xFFFFFFFC); BACK(1010, 0x3); BACK(1013, 0); BACK(1019, 0x1FF); BACK(1019, 0); BACK(282, 0x8000003F); BACK(282, 0);
  BACK(272, 0xFFFFFFFF); BACK(273, 0x1234); BACK(26, 0xFFFFFFFF); BACK(27, 0xFFFFFFFF); BACK(18, 0xFFFFFFFF); BACK(19, 0xFFFFFFFF);
  BACK(1020, 0x15000001); BACK(1022, 1); BACK(1020, 0x05000001); BACK(1020, 0x15000001); BACK(1020, 0x15000005); BACK(1020, 0x05000005);
  BACK(1021, 0x0A000001); BACK(1022, 0); d(mfspr(1020)); BACK(1021, 0x0A000001);
  BACK(953, 0x1234); d(mfspr(937)); BACK(954, 0x2345); d(mfspr(938)); BACK(957, 0x3456); d(mfspr(941)); BACK(958, 0x4567); d(mfspr(942));
  BACK(920, 0xFFFFFFFF); BACK(920, 0xE0000000); BACK(1008, 0x0011CC64); BACK(1008, 0x0011C464); BACK(922, 0x00A00001); BACK(923, 0xE0000010);
  mtspr(921, 0x0C008000); d(mfspr(921)); BACK(913, 0xFFFFFFFF); BACK(913, 0);
  mtspr(914, 0x00040004); mtspr(915, 0x00070007); clear();

  section(0x02);                  // failed accesses of every kind: nothing is at 0x20000000
  for (u32 k = 0; k < OPS; k++) { ops[k](0x20000010); d(rv); d(rb); show(); if (id % 256 > 200) section((id >> 8) + 1); }
  section(0x08);
  static const op_fn quiet[] = {o_dcbf, o_dcbst, o_dcbt, o_icbi};
  for (u32 k = 0; k < 4; k++) { quiet[k](0x20000010); show(); }
  o_lwarx(0x20000010); d(rv); show(); o_stwcx(0x20000010); d(rv); show();
  bus_error();
  section(0x09);                  // and at other addresses, which may be something
  static const u32 where[] = {0, 0x4, 0x10000000, 0x3FFFFFFC, 0x40000000, 0x41FFFFFC, 0x42000000, 0x4FFFFFFC, 0x70000000, 0x7E000000, 0x7FFFFFFC,
    0x81800000, 0x81FFFFFC, 0x82000000, 0x84001000, 0x87FFFFFC, 0x90000000, 0xA0000000, 0xC1800000, 0xD0000000, 0xE0000000, 0xE0003FFC,
    0xE0004000, 0xF0000000, 0xFFFFFFFC};
  for (u32 k = 0; k < sizeof where / 4; k++) {
    static u32 low; if (where[k] == 0x82000000) low = MEM32(0x80000000);
    o_lwz(where[k]); u32 old = rv; d(where[k] < 0x82000000 || where[k] == 0x84001000 ? 0 : rv); o_stw(where[k]); o_lwz(where[k]); d(rv);
    if (rv == 0x11223344) MEM32(where[k]) = where[k] == 0x82000000 ? low : old;
    d(count); d(history); clear(); bus_error();
  }
  section(0x0A);
  MEM32(0x40000000) = 0xABCD0001; MEM32(0x72000004) = 0xABCD0002; MEM32(0x7E000008) = 0xABCD0003;
  d(MEM32(0x7E000000)); d(MEM32(0x44000000)); d(MEM32(0x7E000004)); d(MEM32(0x46000004)); d(MEM32(0x70000008)); d(count); d(history); clear();

  section(0x0B);                  // uncached writes of odd sizes repeat their data; the interrupt cause shows it
  for (u32 k = 0; k < 24; k++) {
    fill(0x80A00000, 32, 0xA0B0C0D0); asm volatile("dcbf 0,%0; sync" : : "r"(0x80A00000));
    static const op_fn w[] = {o_stw, o_sth, o_stb}; w[k % 3](0xC0A00008 + k / 3); d(sum(0xC0A00000, 32)); bus_error();
  }
  static const op_fn wide[] = {o_stfd, o_stfs, o_stmw, o_stswi, o_psqstb, o_psqsth, o_psqst1b, o_psqst};
  for (u32 k = 0; k < 24; k++) { fill(0xC0A00000, 96, 0x10203040); wide[k % 8](0xC0A00010 + k / 8 * 4); d(sum(0xC0A00000, 96)); bus_error(); }

  section(0x0C);                  // BATs
  u32 b2u = mfspr(540), b2l = mfspr(541);
  fill(0x80A00000, 0x80000, 0x12345678);
  mtspr(541, 0x00A00002); mtspr(540, 0x30000002); d(MEM32(0x30000004)); d(MEM32(0x3001FFFC)); d(MEM32(0x30020000)); show();
  MEM32(0x30000100) = 0xCAFE; d(MEM32(0x80A00100));
  mtspr(540, 0x3000000E); d(MEM32(0x30020000)); d(MEM32(0x3007FFFC)); d(MEM32(0x30080000)); show();
  d(walk(0x30000000, 64, 0x1FF0)); d(walk(0x3007FE00, 32, 16)); show();
  mtspr(541, 0x00A40002); d(MEM32(0x30000004)); d(walk(0x30000000, 64, 0x1FF0));
  mtspr(540, 0x30000016); d(MEM32(0x30020000)); d(MEM32(0x30040000)); d(MEM32(0x30080000)); show();   // a mask with a hole
  mtspr(540, 0x3000000C); d(MEM32(0x30000004)); show();                                            // not valid
  mtspr(541, 0x00A0002A); mtspr(540, 0x3000000E); o_stb(0x30000003); o_sth(0x30000041); o_stw(0x30000084); d(sum(0x80A00000, 256)); bus_error();
  mtspr(541, 0x0C00002A); mtspr(540, 0x30000002); d(MEM32(0x3000302C) >> 28); d(*(volatile u16 *)0x3000206E & 1); show();
  mtspr(541, 0x7E000002); mtspr(540, 0x30000002); d(MEM32(0x30000008)); show(); bus_error();
  mtspr(541, 0xE0000002); mtspr(540, 0xE0000006); MEM32(0xE0000000) = 0x4C31; MEM32(0xE003FFFC) = 0x4C32; d(MEM32(0xE0000000)); d(MEM32(0xE003FFFC)); show();
  fill(0x80A00000, 0x2000, 0x55AA1234); mtspr(922, 0x00A00000 | 1); mtspr(923, 0xE0001000 | 0x10 | 2 | 4); d(mfspr(923)); d(sum(0xE0001000, 160)); d(sum(0xE0000F00, 0x400));
  mtspr(922, 0x00A10000 | 0); mtspr(923, 0xE0001000 | 2); d(sum(0x80A10000, 0x1000)); show(); bus_error();
  // Code through its own BAT, and changing under it.
  put_code(0x80A00000, 0x111); put_code(0x80A40000, 0x222); code_changed((void *)0x80A00000); code_changed((void *)0x80A40000);
  mtspr(531, 0x00A00002); mtspr(530, 0x30000002); d(call(0x30000000));
  mtspr(531, 0x00A40002); d(call(0x30000000)); mtspr(530, 0);
  mtspr(540, 0); mtspr(541, 0);

  section(0x0D);                  // page tables
  paging(); mtsr(5, 0x00123456); mtsr(6, 0x10000777); mtsr(2, 0x00000ABC);
  fill(0x80A00000, 0x10000, 0x31415926);
  u32 p0 = map(0x123456, 0x50000000, 0xA00000, 0, 0, 0), p1 = map(0x123456, 0x50001000, 0xA05000, 0, 1, 7), p2 = map(0x123456, 0x5C002000, 0xA02000, 0, 0, 3);
  d(MEM32(0x50000010)); d(MEM32(p0 + 4)); MEM32(0x50000010) = 0xF00D; d(MEM32(0x80A00010)); d(MEM32(p0 + 4));
  d(MEM32(0x50001010)); d(MEM32(p1 + 4)); MEM32(0x50001010) = 0xF00E; d(MEM32(0x80A05010)); d(MEM32(p1 + 4));
  d(MEM32(0x5C002010)); MEM32(0x5C002020) = 0xF00F; d(MEM32(0x80A02020)); d(MEM32(p2 + 4)); show();
  for (u32 k = 0; k < 16; k++) { ops[k * 2 % OPS](0x50000FF9 + k % 7); d(rv); }          // from one page into another
  d(sum(0x80A00F00, 256)); d(sum(0x80A05000, 256)); show();
  o_lwz(0x50001FFE); d(rv); show(); o_stw(0x50001FFE); d(sum(0x80A05F00, 256)); show(); o_lmw(0x50001FF0); d(rv); show(); o_stmw(0x50001FF0); show();
  o_stfd(0x50001FFC); show(); o_lfd(0x50001FFC); d(rv); show(); o_stfd(0x50001FFA); show(); o_lwzu(0x50002000); d(rv); d(rb); show(); o_psql(0x50001FFC); d(rv); show();
  d(sum(0x80A05F00, 256));
  section(0x0E);
  d(walk(0x50000000, 96, 0x54)); d(walk(0x5C002000, 64, 0x3C)); d(walk(0x80A03000, 64, 0x3C)); show();
  MEM32(p0 + 4) = 0xA06002; tlbie(0x50000000); d(MEM32(0x50000010)); d(MEM32(p0 + 4)); d(walk(0x50000000, 96, 0x24)); d(sum(0x80A06000, 0x1000));
  mtsr(5, 0x00123457); o_lwz(0x50000010); d(rv); show(); mtsr(5, 0x00123456); d(MEM32(0x50000010)); show();
  mtsr(5, 0x80000000); tlbie(0x50000000); o_lwz(0x50000010); d(rv); show(); o_dcbz(0x50000000); show(); mtsr(5, 0x00123456);
  MEM32(p0) = 0; tlbie(0x50000000); o_lwz(0x50000010); d(rv); show(); o_dcbz(0x50000010); show(); o_stb(0x50000011); show();
  map(0x123456, 0x50000000, 0x0C003000, 5, 0, 0); tlbie(0x50000000); d(MEM32(0x5000002C) >> 28); show();                 // devices
  map(0x123456, 0x50000000, 0xA07000, 5, 0, 0); tlbie(0x50000000); o_stb(0x50000003); o_sth(0x50000FFE); o_stw(0x50000021); d(sum(0x80A07000, 0x1000)); bus_error();
  o_dcbz(0x50000040); d(sum(0x80A07000, 0x1000)); show();
  map(0x123456, 0x50003000, 0x10000000, 0, 0, 1); d(MEM32(0x50003000)); show(); bus_error();                              // no such memory
  // Code in pages: remapped, patched, not executable, missing.
  section(0x0F);
  u32 pc0 = map(0xABC, 0x20000000, 0xA08000, 0, 0, 0); put_code(0x80A08000, 0x333); put_code(0x80A09000, 0x444); code_changed((void *)0x80A08000); code_changed((void *)0x80A09000);
  for (int k = 0; k < 3; k++) d(call(0x20000000)); d(MEM32(pc0 + 4));
  MEM32(pc0 + 4) = 0xA09002; tlbie(0x20000000); d(call(0x20000000));
  put_code(0x80A09000, 0x555); code_changed((void *)0x80A09000); d(call(0x20000000));
  put_code(0x20000000, 0x666); code_changed((void *)0x20000000); d(call(0x20000000)); show();
  MEM32(0x80A09FFC) = 0x38600777; map(0xABC, 0x20001000, 0xA08000, 0, 0, 0); MEM32(0x80A08000) = 0x38630001; code_changed((void *)0x80A08000); code_changed((void *)0x80A09FE0); d(call(0x20000FFC));
  MEM32(0x80A09FFC) = 0x38600778; code_changed((void *)0x20000FE0); d(call(0x20000FFC)); show();
#define CALL_BAD(at) asm volatile("lis 4,1f@h\n ori 4,4,1f@l\n stw 4,0(%1)\n mtctr %0\n bctrl\n1:" : : "r"(at), "b"(&resume) : "ctr", "lr", "r4", "memory")
  CALL_BAD(0x20005000); show();
  map(0x777, 0x60000000, 0xA09000, 0, 0, 0); CALL_BAD(0x60000000); show(); mtsr(6, 0x00000777); d(call(0x60000000)); show();
  section(0x10);                  // demand paging
  o_lwz(0x5C000000); int faults = count != 0; clear();
  stress(0x50000000, 0x123456, 4000, faults); mtsr(5, 0x00000042); stress(0x5C000000, 0x42, 4000, faults); mtsr(2, 0x00FFFFFF); stress(0x2FFD0000, 0xFFFFFF, 3000, faults);

  section(0x11);                  // no translation of data
  u32 m = mfmsr();
#define REAL(ins, a, v) ({ u32 v_ = v; asm volatile("mtmsr %1\n isync\n" ins "\n sync\n mtmsr %2\n isync" : "+r"(v_) : "r"(m & ~0x10), "r"(m), "b"(a) : "memory"); v_; })
  MEM32(0x80A00000) = 0x600D; d(REAL("lwz %0,0(%3)", 0xA00000, 0)); REAL("stw %0,0(%3)", 0xA00004, 0x600E); d(MEM32(0x80A00004));
  d(REAL("lwz %0,0(%3)", 0x80A00000, 5)); show(); bus_error(); d(REAL("lwz %0,0(%3)", 0x0C00302C, 0) >> 28); d(REAL("lwz %0,0(%3)", 0x02A00000, 0));
  d(REAL("lwz %0,0(%3)", 0xE0000000, 0)); d(REAL("lwz %0,0(%3)", 0x50000000, 5)); show(); bus_error(); REAL("dcbz 0,%3", 0xA00000, 0); d(MEM32(0x80A00000));

  section(0x12);                  // program and other exceptions
  asm volatile("trap"); show(); asm volatile("twi 16,%0,5" : : "r"(4)); show(); asm volatile("twi 16,%0,5" : : "r"(6)); show(); asm volatile("tw 4,%0,%0" : : "r"(6)); show();
  asm volatile("sc"); show();
  mtmsr(m & ~0x2000); asm volatile("fmr 1,1"); show(); o_lwz(0x80A00000); asm volatile("stfd 1,0(%0)" : : "b"(0x80A00000)); show();
  asm volatile("ps_add 1,1,1"); show(); asm volatile("lfsx 1,0,%0" : : "r"(0x80A00000)); show(); mtmsr(m);
  o_lwarx(0x80A00002); d(rv); show(); o_stwcx(0x80A00001); d(rv); show();
  o_lwarx(0x80A00004); d(rv); o_stwcx(0x80A00008); d(rv); o_stwcx(0x80A00004); d(rv); o_stwcx(0x80A00004); d(rv); show();
  mtspr(1008, 0x00118464); o_dcbz(0x80A00044); show(); mtspr(1008, 0x0011C464);
  asm volatile("dcbz_l 0,%0" : : "r"(0x80A00000)); show();
  mtspr(541, 0xE0000002); mtspr(540, 0xE0000006); mtspr(920, 0xF0000000); asm volatile("dcbz_l 0,%0" : : "r"(0xE0000000)); d(MEM32(0xE0000000)); show();
  mtspr(920, 0xC0000000); asm volatile("ps_mr 1,1"); show(); o_psql(0x80A00000); d(rv); clear(); mtspr(920, 0x60000000); asm volatile("ps_mr 1,1"); show();
  asm volatile("psq_l 1,0(%0),0,0" : : "b"(0x80A00000)); show(); mtspr(920, 0xE0000000); clear();
  asm volatile("mtfsfi 0,0\n mtfsfi 1,0\n mtfsfi 2,0\n mtfsfi 3,0\n mtfsfi 5,0\n mtfsfi 6,0\n mtfsfi 7,0" : : : "fr0");
#define FPSCR() ({ static double f_; asm volatile("mffs 1\n stfd 1,0(%0)" : : "b"(&f_) : "fr1", "memory"); ((volatile u32 *)&f_)[1]; })
#define CR() ({ u32 v_; asm volatile("mfcr %0" : "=r"(v_)); v_; })
  d(FPSCR()); asm volatile("mtfsb1 3"); d(FPSCR()); asm volatile("mtfsb0 0"); d(FPSCR()); asm volatile("mtfsb1 3"); d(FPSCR()); asm volatile("mtfsb1 21"); d(FPSCR());
  { u32 c; asm volatile("mcrfs 7,0\n mfcr %0" : "=r"(c) : : "cr7"); d(c & 15); d(FPSCR()); asm volatile("mcrfs 7,5\n mfcr %0" : "=r"(c) : : "cr7"); d(c & 15); d(FPSCR()); }
  asm volatile("mtfsfi 0,0\n mtfsfi 1,0\n mtfsfi 5,0");

  section(0x13);                  // interrupts: the decrementer by hand and by time, and the counters
  mtspr(22, 0x7FFFFFFF); mtspr(22, 0x80000000); show(); mtmsr(m | 0x8000); mtmsr(m); d(count); d(vec); d(srr1); clear();
  mtspr(22, 0xF0000000); mtmsr(m | 0x8000); mtmsr(m); d(count); clear();
  mtspr(22, 1000); mtmsr(m | 0x8000); while (!count); mtmsr(m); d(count); d(vec); d(srr1); clear(); mtspr(22, 0x7FFFFFFF);
  mtspr(953, 0); mtspr(954, 0); mtspr(952, 0x40 | 1); for (volatile int k = 0; k < 500; k++); mtspr(952, 0);
  d(mfspr(953) > 1000 && mfspr(953) < 100000); d(mfspr(954) > 1000); d(mfspr(937) == mfspr(953)); u32 c = mfspr(953); for (volatile int k = 0; k < 50; k++); d(mfspr(953) - c);
  mtspr(953, 0x7FFFF000); mtspr(952, 0x8040); mtmsr(m | 0x8000); for (volatile int k = 0; k < 50000 && !count; k++) ; mtmsr(m); mtspr(952, 0); mtspr(953, 0); d(count != 0); d(vec); clear();
  mtmsr(m | 0x8000); mtmsr(m); clear();

  section(0x14);                  // changed code, with icbi and with dcbf
  put_code(0x80A00000, 1); code_changed((void *)0x80A00000); d(call(0x80A00000)); put_code(0x80A00000, 2); code_changed((void *)0x80A00000); d(call(0x80A00000));
  put_code(0x80A00000, 3); asm volatile("dcbf 0,%0; sync; icbi 0,%0; isync" : : "r"(0xC0A00000)); asm volatile("dcbf 0,%0; sync; icbi 0,%0; isync" : : "r"(0x80A00000)); d(call(0x80A00000));
  u32 h = 0; for (u32 k = 0; k < 300; k++) { put_code(0x80A00020, k); code_changed((void *)0x80A00020); h = h * 31 + call(0x80A00020); } d(h);
  for (u32 k = 0; k < 40; k++) MEM32(0x80A01000 + k * 4) = 0x38630001; MEM32(0x80A010A0) = 0x4E800020; for (u32 k = 0; k < 192; k += 32) code_changed((void *)(0x80A01000 + k));
  { u32 x = call(0x80A01000), y; MEM32(0x80A01090) = 0x60000000; code_changed((void *)0x80A01090); y = call(0x80A01000); d(call(0x80A01000) - y); (void)x; }
  mtspr(540, b2u); mtspr(541, b2l); (void)fkeep;
  section(0x20);                  // user mode; Dolphin's translator lets some of these pass and may not come back
  static void (*const priv[])(void) = {u_mfmsr, u_lr, u_ctr, u_xer, u_sprg, u_hid0, u_dec, u_mfsr, u_dcbi, u_tlbie, u_mtsr, u_rfi, u_mtmsr};
  for (u32 k = 0; k < sizeof priv / 4; k++) { in_user(priv[k]); d(user_ret); d(count); d(history); clear(); }
  uart("BENCH end");
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
