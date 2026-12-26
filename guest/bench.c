// Freestanding GameCube benchmark. Prints "name checksum" over the debug UART, which Dolphin logs
// as OSREPORT, so results and host timings are comparable between emulators.
typedef unsigned int u32; typedef unsigned char u8; typedef unsigned long long u64; typedef unsigned short u16;
#define EXI ((volatile u32 *)0xCC006800)
#ifndef SCALE
#define SCALE 1
#endif
#define NI __attribute__((noinline))

static void exi_imm(u32 v, int n) { EXI[4] = v; EXI[3] = ((n - 1) << 4) | (1 << 2) | 1; while (EXI[3] & 1); }
static void uart(const char *s) {
  EXI[0] = (2 << 7) | (3 << 4);
  exi_imm(0xA0010000, 4);
  for (; *s; s++) exi_imm((u32)(u8)*s << 24, 1);
  exi_imm((u32)'\r' << 24, 1);
  EXI[0] = 0;
}
static void report(const char *name, u32 v) {
  static char b[64]; int n = 0;
  const char *p = "BENCH "; while (*p) b[n++] = *p++;
  while (*name) b[n++] = *name++;
  b[n++] = ' ';
  for (int i = 28; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
  b[n] = 0; uart(b);
}

static u32 fbits(float f) { union { float f; u32 u; } x; x.f = f; return x.u; }
static u32 dbits(double f) { union { double f; u32 u[2]; } x; x.f = f; return x.u[0] ^ x.u[1]; }

NI u32 k_int(u32 n) {
  u32 a = 1, b = 0x9e3779b9, c = 7;
  for (u32 i = 0; i < n; i++) {
    a = a * 1664525 + 1013904223; b ^= a >> 13; b = (b << 7) | (b >> 25); c += b ^ i;
    if (c & 1) a += c; else b -= a;
  }
  return a ^ b ^ c;
}
static u8 sieve_mem[1 << 20];
NI u32 k_sieve(u32 reps) {
  u32 cnt = 0;
  for (u32 r = 0; r < reps; r++) {
    for (u32 i = 0; i < sizeof sieve_mem; i++) sieve_mem[i] = 1;
    cnt = 0;
    for (u32 i = 2; i < sizeof sieve_mem; i++)
      if (sieve_mem[i]) { cnt++; for (u32 j = i * 2; j < sizeof sieve_mem; j += i) sieve_mem[j] = 0; }
  }
  return cnt;
}
NI u32 fib(u32 n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static u32 crct[256];
NI u32 k_crc(u32 reps) {
  for (u32 i = 0; i < 256; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >> 1) : c >> 1; crct[i] = c; }
  u32 c = ~0u;
  for (u32 r = 0; r < reps; r++) for (u32 i = 0; i < 65536; i++) c = crct[(c ^ sieve_mem[i]) & 255] ^ (c >> 8);
  return ~c;
}
NI u32 k_mandel(int w) {
  u32 sum = 0;
  for (int y = 0; y < w; y++) for (int x = 0; x < w; x++) {
    float cr = 3.0f * x / w - 2.0f, ci = 2.0f * y / w - 1.0f, a = 0, b = 0; int i = 0;
    while (i < 200) { float a2 = a * a, b2 = b * b; if (a2 + b2 > 4.0f) break; b = 2.0f * a * b + ci; a = a2 - b2 + cr; i++; }
    sum = sum * 31 + i;
  }
  return sum;
}
static double A[64][64], B[64][64], C[64][64];
NI u32 k_matd(u32 reps) {
  for (int i = 0; i < 64; i++) for (int j = 0; j < 64; j++) { A[i][j] = i * 0.5 - j * 0.25; B[i][j] = 1.0 / (i + j + 1); }
  for (u32 r = 0; r < reps; r++) {
    for (int i = 0; i < 64; i++) for (int j = 0; j < 64; j++) { double s = 0; for (int k = 0; k < 64; k++) s += A[i][k] * B[k][j]; C[i][j] = s; }
    A[r & 63][(r * 7) & 63] += C[3][5] * 1e-3;
  }
  u32 h = 0; for (int i = 0; i < 64; i++) for (int j = 0; j < 64; j++) h = h * 33 + dbits(C[i][j]);
  return h;
}
// 4x3 matrix times vector with paired singles, the shape of most GameCube math libraries.
static float mtx[12] __attribute__((aligned(32))) = {0.99f, 0.01f, 0.02f, 0.1f, -0.01f, 0.98f, 0.03f, 0.2f, 0.005f, -0.02f, 0.97f, 0.3f};
static float vecs[256][4] __attribute__((aligned(32)));
NI u32 k_ps(u32 reps) {
  for (int i = 0; i < 256; i++) { vecs[i][0] = i; vecs[i][1] = i * 0.5f; vecs[i][2] = 1; vecs[i][3] = 1; }
  for (u32 r = 0; r < reps; r++) for (int i = 0; i < 256; i++) {
    float *v = vecs[i], *m = mtx;
    asm volatile("psq_l 0,0(%0),0,0\n psq_l 1,8(%0),0,0\n"
                 "psq_l 2,0(%1),0,0\n psq_l 3,8(%1),0,0\n ps_mul 8,2,0\n ps_madd 8,3,1,8\n ps_sum0 8,8,8,8\n"
                 "psq_l 4,16(%1),0,0\n psq_l 5,24(%1),0,0\n ps_mul 9,4,0\n ps_madd 9,5,1,9\n ps_sum0 9,9,9,9\n"
                 "psq_l 6,32(%1),0,0\n psq_l 7,40(%1),0,0\n ps_mul 10,6,0\n ps_madd 10,7,1,10\n ps_sum0 10,10,10,10\n"
                 "ps_merge00 8,8,9\n psq_st 8,0(%0),0,0\n stfs 10,8(%0)\n"
                 : : "b"(v), "b"(m) : "fr0","fr1","fr2","fr3","fr4","fr5","fr6","fr7","fr8","fr9","fr10","memory");
  }
  u32 h = 0; for (int i = 0; i < 256; i++) for (int j = 0; j < 3; j++) h = h * 33 + fbits(vecs[i][j]);
  return h;
}
static u32 buf[65536];
NI u32 k_sort(u32 reps) {
  u32 h = 0;
  for (u32 r = 0; r < reps; r++) {
    u32 s = r + 1; for (int i = 0; i < 65536; i++) { s = s * 1103515245 + 12345; buf[i] = s >> 4; }
    for (int gap = 32768; gap > 0; gap /= 2) for (int i = gap; i < 65536; i++) {
      u32 t = buf[i]; int j = i; for (; j >= gap && buf[j - gap] > t; j -= gap) buf[j] = buf[j - gap]; buf[j] = t; }
    h = h * 31 + buf[100] + buf[60000];
  }
  return h;
}
void cmain(void) {
  asm volatile("mtspr 912,%0" : : "r"(0));
  uart("BENCH start");
  report("int", k_int(200000000u * SCALE));
  report("sieve", k_sieve(40 * SCALE));
  report("fib", fib(36) * SCALE);
  report("crc", k_crc(1500 * SCALE));
  report("sort", k_sort(12 * SCALE));
  report("mandel", k_mandel(420 * SCALE));
  report("matd", k_matd(500 * SCALE));
  report("ps", k_ps(100000 * SCALE));
  uart("BENCH end");
  *(volatile u32 *)0xCC003024 = 0;
  for (;;);
}
asm(".globl _start\n.section .init,\"ax\"\n_start:\n lis 1,0x8100\n li 0,0\n stwu 0,-64(1)\n lis 13,_SDA_BASE_@ha\n la 13,_SDA_BASE_@l(13)\n lis 2,_SDA2_BASE_@ha\n la 2,_SDA2_BASE_@l(2)\n b cmain\n.text\n");
