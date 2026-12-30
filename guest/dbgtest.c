// For the debugger's checks (check_db.py): loops, calls, code that is overwritten, accesses of every size to
// known places, floats and paired singles, and the operating system's list of threads as games have it.
// Prints a sum of what it did last, so that a debugger that disturbs it is found out.
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
#define EXI ((volatile u32 *)0xCC006800)
#define NOINLINE __attribute__((noinline, noclone))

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

volatile u32 rounds, total;
u32 cell[16] __attribute__((aligned(32)));
double real[4] __attribute__((aligned(32)));
float pair[4] __attribute__((aligned(32))) = {1.5f, -2.0f, 0.25f, 8.0f};

// A hot loop: its body is one block that jumps to itself.
NOINLINE u32 hot(u32 n) {
  u32 s = 0;
  asm volatile("mtctr %1\n.globl hot_loop\nhot_loop:\n add %0,%0,%1\n addi %1,%1,3\n xori %0,%0,0x55\n bdnz hot_loop" : "+r"(s), "+b"(n) : : "ctr");
  return s;
}
NOINLINE u32 leaf(u32 a) { total += a; return a * 3 + 1; }
NOINLINE u32 middle(u32 a) { return leaf(a) + leaf(a + 1); }
NOINLINE u32 outer(u32 a) { return middle(a) ^ middle(a + 7); }

// Every kind of store, then every kind of load, one instruction each, at fixed offsets.
NOINLINE void stores(u8 *p, u32 v) {
  asm volatile(".globl store_1\nstore_1: stb %1,1(%0)\n.globl store_2\nstore_2: sth %1,6(%0)\n.globl store_4\nstore_4: stw %1,8(%0)\n"
    ".globl store_x\nstore_x: stwx %1,%0,%2\n.globl store_r\nstore_r: stwbrx %1,%0,%3\n.globl store_m\nstore_m: stmw 28,32(%0)\n"
    ".globl store_z\nstore_z: dcbz 0,%4\n" : : "b"(p), "r"(v), "r"(16), "r"(20), "r"(p + 32) : "memory");
}
NOINLINE u32 loads(u8 *p) {
  u32 a, b, c, e;
  asm volatile(".globl load_1\nload_1: lbz %0,1(%4)\n.globl load_2\nload_2: lhz %1,6(%4)\n.globl load_4\nload_4: lwz %2,8(%4)\n"
    ".globl load_x\nload_x: lwzx %3,%4,%5\n" : "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(e) : "b"(p), "r"(16) : "memory");
  return a + b + c + e;
}
NOINLINE void floats(double *q, float *f) {
  asm volatile("lfs 1,0(%1)\n lfs 2,4(%1)\n fadd 3,1,2\n.globl store_d\nstore_d: stfd 3,8(%0)\n.globl load_d\nload_d: lfd 4,8(%0)\n"
    ".globl load_p\nload_p: psq_l 5,8(%1),0,0\n ps_mul 6,5,5\n.globl store_p\nstore_p: psq_st 6,16(%0),0,0\n.globl store_s\nstore_s: stfs 1,24(%0)\n"
    : : "b"(q), "b"(f) : "fr1", "fr2", "fr3", "fr4", "fr5", "fr6", "memory");
}

// Two instructions that are written again and again: li r3,N; blr.
u32 fresh[8] __attribute__((aligned(32)));
NOINLINE u32 patched(u32 n) {
  fresh[0] = 0x38600000 | (n & 0x7FFF); fresh[1] = 0x4E800020;
  asm volatile("dcbst 0,%0\n sync\n icbi 0,%0\n sync\n isync" : : "r"(fresh) : "memory");
  return ((u32 (*)(void))fresh)();
}

// Threads as the SDK's OSThread has them, linked at 0x800000DC, with the running one at 0x800000E4.
struct thread { u32 gpr[32], cr, lr, ctr, xer; double fpr[32]; u32 pad0, fpscr, srr0, srr1; u16 mode, state0; u32 gqr[8]; u32 pad1; double psf[32];
  u16 state, detached; int suspend, prio, base; u32 exit; u32 queue, qnext, qprev, jhead, jtail, mutex, mhead, mtail; struct thread *next, *prev; u32 stack, end; int error; u32 own[2]; };
struct thread threads[3] __attribute__((aligned(8)));
static u32 stacks[3][32];
static void make_threads(void) {
  for (int k = 0; k < 3; k++) {
    struct thread *t = &threads[k];
    for (u32 n = 0; n < sizeof *t / 4; n++) ((u32 *)t)[n] = 0;
    t->state = k == 0 ? 2 : k == 1 ? 1 : 4; t->prio = 16 - k; t->base = 16; t->suspend = k == 2;
    t->next = k < 2 ? t + 1 : 0; t->prev = k ? t - 1 : 0;
    t->stack = (u32)&stacks[k][32]; t->end = (u32)&stacks[k][0]; stacks[k][0] = 0xDEADBABE;
    t->srr0 = (u32)leaf + 4 * k; t->lr = (u32)middle; t->gpr[1] = t->stack - 32;
    ((u32 *)t->gpr[1])[0] = t->stack - 16; ((u32 *)(t->stack - 16))[0] = 0; ((u32 *)(t->stack - 16))[1] = (u32)outer + 8;
  }
  *(volatile u32 *)0x800000DC = (u32)&threads[0]; *(volatile u32 *)0x800000E0 = (u32)&threads[2]; *(volatile u32 *)0x800000E4 = (u32)&threads[0];
}

void cmain(void) {
  asm volatile("mtspr 912,%0" : : "r"(0));  // GQR0: floats
  uart("BENCH start");
  make_threads();
  u32 h = 0x811C9DC5;
  for (rounds = 0; rounds < 300; rounds++) {
    h = (h ^ hot(200)) * 16777619;
    h = (h ^ outer(rounds)) * 16777619;
    stores((u8 *)cell, h);
    h = (h ^ loads((u8 *)cell)) * 16777619;
    floats(real, pair);
    u32 top; asm volatile(".globl load_h\nload_h: lwz %0,8(%1)" : "=r"(top) : "b"(real) : "memory");
    h = (h ^ top) * 16777619;
    h = (h ^ patched(rounds)) * 16777619;
    if (rounds % 60 == 59) d(h);
  }
  d(h); d(total);
  uart("BENCH end");
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8170\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
