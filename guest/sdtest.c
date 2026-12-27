// Uses SD cards by way of libogc's own driver, in slot A and B and serial port 2, and a file system on one of them.
#include <gccore.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fat.h>
#include <sdcard/gcsd.h>
#include <ogc/exi.h>
static void uart(const char *s) {
  volatile u32 *e = (volatile u32 *)0xCC006800;
  e[0] = (2 << 7) | (3 << 4);
  e[4] = 0xA0010000; e[3] = 0x35; while (e[3] & 1);
  for (; ; s++) { e[4] = (u32)(u8)(*s ? *s : '\r') << 24; e[3] = 5; while (e[3] & 1); if (!*s) break; }
  e[0] = 0;
}
static char line[128];
#define say(...) (snprintf(line, sizeof line, __VA_ARGS__), uart(line))
static u8 a[512 * 9] __attribute__((aligned(32))), b[512 * 9] __attribute__((aligned(32)));
static u32 sum(const u8 *p, u32 n) { u32 v = 0; while (n--) v = (v << 5 | v >> 27) + *p++; return v; }
static void disk(const char *name, const DISC_INTERFACE *d) {
  // libogc sees nothing in a slot for the first third of a second.
  int there = 0;
  for (int i = 0; i < 20 && !there; i++) { there = d->startup() && d->isInserted(); if (!there) usleep(50000); }
  say("SD %s there %d", name, there);
  if (!there) return;
  int ok = d->readSectors(5, 1, a); say("SD %s one %d %08x", name, ok, (unsigned)sum(a, 512));
  ok = d->readSectors(100, 9, a); say("SD %s nine %d %08x", name, ok, (unsigned)sum(a, sizeof a));
  for (u32 i = 0; i < sizeof b; i++) b[i] = i * 13 + (i >> 8);
  ok = d->writeSectors(200, 9, b); say("SD %s write %d", name, ok);
  ok = d->writeSectors(300, 1, b + 512); say("SD %s write one %d", name, ok);
  memset(a, 0, sizeof a);
  ok = d->readSectors(200, 9, a); say("SD %s same %d %d", name, ok, !memcmp(a, b, sizeof a));
  ok = d->readSectors(300, 1, a); say("SD %s same %d %d", name, ok, !memcmp(a, b + 512, 512));
  d->shutdown();
}
int main(void) {
  uart("SD start");
  disk("a", &__io_gcsda); disk("b", &__io_gcsdb); disk("2", &__io_gcsd2);
  if (fatMountSimple("sd", &__io_gcsda)) {
    FILE *f = fopen("sd:/hello.txt", "r"); char t[32] = "";
    if (f) { fgets(t, sizeof t, f); fclose(f); }
    say("SD file %s", t);
    f = fopen("sd:/made here.txt", "w");
    if (f) { for (int i = 0; i < 5000; i++) fprintf(f, "%d\n", i); fclose(f); }
    fatUnmount("sd");
  } else uart("SD no files");
  uart("SD end");
  *(volatile u32 *)0xCC003024 = 0;
  for (;;);
}
