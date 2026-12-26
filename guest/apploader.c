// A minimal GameCube apploader: loads the disc's main program and file table.
typedef unsigned u32;
typedef void (*report_fn)(const char *, ...);
#define DOL ((volatile u32 *)0x81100000)
static int stage;
static u32 dol_at, fst_at, fst_size, fst_to;

static void init(report_fn report) { report("apploader\n"); stage = 0; }
static int step(u32 *to, u32 *n, u32 *from) {
  volatile u32 *head = (u32 *)0x81100200;
  if (stage == 0) { *to = 0x81100200; *n = 0x20; *from = 0x420; stage = 1; return 1; }
  if (stage == 1) {
    dol_at = head[0]; fst_at = head[1]; fst_size = head[2];
    *to = 0x81100000; *n = 0x100; *from = dol_at; stage = 2; return 1;
  }
  while (stage < 20) {
    int k = stage++ - 2;
    u32 len = DOL[36 + k];
    if (!len) continue;
    *from = dol_at + DOL[k]; *to = DOL[18 + k]; *n = len;
    return 1;
  }
  if (stage == 20) {
    fst_to = (0x81700000 - fst_size) & ~31u;
    *to = fst_to; *n = fst_size; *from = fst_at; stage = 21; return 1;
  }
  return 0;
}
static u32 done(void) {
  *(u32 *)0x80000038 = fst_to;
  *(u32 *)0x8000003C = fst_size;
  return DOL[56];
}
__attribute__((section(".start"))) void entry(void **i, void **m, void **c) { *i = init; *m = step; *c = done; }
