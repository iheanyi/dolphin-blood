// Platform shim: the host facilities Blood has no portable binding for.
#define _GNU_SOURCE
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#endif
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

// Where translated code lives, for the fault handler.
static struct { uint64_t at, len; } codes[8];
static unsigned code_count;
uint64_t host_code_map(uint64_t len) {
#if defined(__APPLE__)
  void *p = mmap(0, len, 7, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
#else
  void *p = mmap(0, len, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
  if (p == MAP_FAILED) return 0;
  codes[code_count % 8].at = (uint64_t)p, codes[code_count % 8].len = len;
  code_count++;
  return (uint64_t)p;
}
void host_code_writable(int32_t on) {
#if defined(__APPLE__)
  pthread_jit_write_protect_np(!on);
#else
  (void)on;
#endif
}
void host_code_flush(uint64_t p, uint64_t n) { __builtin___clear_cache((char *)p, (char *)p + n); }

uint64_t host_zeroed(uint64_t len) {
  void *p = mmap(0, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
  return p == MAP_FAILED ? 0 : (uint64_t)p;
}
// Gives back what `host_zeroed`, `host_file_map` or `host_card_map` returned.
void host_unmap(uint64_t p, uint64_t len) { if (p) munmap((void *)p, len); }
// Zeroes whole pages that `host_zeroed` returned by handing them back to the system.
int32_t host_zero_again(uint64_t p, uint64_t len) {
  return mmap((void *)p, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE | MAP_FIXED, -1, 0) != MAP_FAILED;
}

// Guest memory: one file, seen through three 4 GiB views that follow each other.
//   0  for the emulator: physical addresses, plus RAM at 0x80000000 and 0xC0000000
//   1  for the game with address translation off: physical addresses
//   2  for the game with address translation on: what the data BATs say (`mmu.blood` fills it in)
// The file holds 32 MiB of RAM (the last 8 aren't fitted, but Dolphin lets games use them), 32 MiB of
// pretend virtual memory and the 256 KiB cache that can be locked. The rest of each view faults.
#define VIEW 0x100100000ull
#define FILE_FAKE 0x2000000
#define FILE_L1 0x4000000
#define FILE_SIZE 0x4040000
#define MIRRORS 4
static struct arena {
  char *base;
  int fd;
  uint32_t faults;          // sites waiting for host_fault_take
  uint64_t site[256];       // address of the site << 8 | bytes from there to the access
} arenas[8];
static unsigned arena_count;
static void catch_faults(void);

static int view_map(struct arena *a, int view, uint64_t ea, uint64_t at, uint64_t len, int prot) {
  return mmap(a->base + view * VIEW + ea, len, prot, MAP_SHARED | MAP_FIXED, a->fd, (off_t)at) != MAP_FAILED;
}
uint64_t host_arena(void) {
#if defined(__APPLE__)
  char name[] = "/tmp/gekko-ram-XXXXXX";
  int fd = mkstemp(name);
  if (fd >= 0) unlink(name);
#else
  int fd = (int)syscall(SYS_memfd_create, "gekko-ram", 0);
#endif
  if (fd < 0 || ftruncate(fd, FILE_SIZE) != 0) return 0;
  char *base = mmap(0, 3 * VIEW, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
  if (base == MAP_FAILED) return 0;
  struct arena *a = &arenas[arena_count++ % 8];
  *a = (struct arena){.base = base, .fd = fd};
  const int rw = PROT_READ | PROT_WRITE;
  int ok = 1;
  for (int view = 0; view < 2; view++) {
    for (uint64_t k = 0; k < MIRRORS; k++) ok &= view_map(a, view, k * FILE_FAKE, 0, FILE_FAKE, rw);
    ok &= view_map(a, view, 0xE0000000ull, FILE_L1, FILE_SIZE - FILE_L1, rw);
  }
  ok &= view_map(a, 0, 0x80000000ull, 0, FILE_FAKE, rw) & view_map(a, 0, 0xC0000000ull, 0, FILE_FAKE, rw);
  ok &= view_map(a, 0, 0x7E000000ull, FILE_FAKE, FILE_FAKE, rw);
  if (!ok) return 0;
  catch_faults();
  return (uint64_t)base;
}
static struct arena *arena_of(uint64_t mem) {
  for (int k = 0; k < 8; k++)
    if ((uint64_t)arenas[k].base == mem) return &arenas[k];
  return 0;
}
// Shows `len` bytes of the file from `at` at guest address `ea` of the translated view; a length of 0
// empties that view.
int32_t host_arena_map(uint64_t mem, uint32_t ea, uint32_t at, uint64_t len, int32_t writable) {
  struct arena *a = arena_of(mem);
  if (!a) return 0;
  if (len == 0) return mmap(a->base + 2 * VIEW, VIEW, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE | MAP_FIXED, -1, 0) != MAP_FAILED;
  return view_map(a, 2, ea, at, len, writable ? PROT_READ | PROT_WRITE : PROT_READ);
}
// Takes one site that faulted, or 0.
uint64_t host_fault_take(uint64_t mem) {
  struct arena *a = arena_of(mem);
  return a && a->faults ? a->site[--a->faults] : 0;
}
void host_fault_drop(uint64_t mem) {
  struct arena *a = arena_of(mem);
  if (a) a->faults = 0;
}

void host_copy_in(uint64_t dst, const uint8_t *src, size_t n) { __builtin_memcpy((void *)dst, src, n); }
void host_log(uint64_t p, uint64_t n) {
  fwrite((void *)p, 1, n, stdout);
  fflush(stdout);
}

// Maps a file read-only. Returns its address (0 on failure) and leaves its size for host_file_size.
static _Thread_local uint64_t file_size;
uint64_t host_file_map(const uint8_t *path, size_t n) {
  char name[4096];
  struct stat st;
  if (n >= sizeof name) return 0;
  memcpy(name, path, n);
  name[n] = 0;
  // "fd:N" is a file that is already open, which is how Android hands over a picked document.
  int fd = strncmp(name, "fd:", 3) == 0 ? dup(atoi(name + 3)) : open(name, O_RDONLY);
  if (fd < 0) return 0;
  void *p = MAP_FAILED;
  if (fstat(fd, &st) == 0 && st.st_size > 0) p = mmap(0, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (p == MAP_FAILED) return 0;
  file_size = (uint64_t)st.st_size;
  return (uint64_t)p;
}
uint64_t host_file_size(void) { return file_size; }

// Maps a memory card file for reading and writing, creating it `len` bytes long if it is missing.
// host_file_size gives its length and host_file_new whether it was created.
static _Thread_local int32_t file_new;
uint64_t host_card_map(const uint8_t *path, size_t n, uint64_t len) {
  char name[4096];
  struct stat st;
  if (n >= sizeof name) return 0;
  memcpy(name, path, n);
  name[n] = 0;
  file_new = 0;
  // A file the app opened, as for `host_file_map`; an empty one is new.
  int given = !strncmp(name, "fd:", 3);
  int fd = given ? dup(atoi(name + 3)) : open(name, O_RDWR);
  if (given && fd < 0) return 0;
  if (given && fstat(fd, &st) == 0 && st.st_size == 0) {
    file_new = 1;
    if (ftruncate(fd, (off_t)len) != 0) return close(fd), 0;
  }
  if (fd < 0) {
    fd = open(name, O_RDWR | O_CREAT | O_EXCL, 0644);
    if (fd < 0) return 0;
    file_new = 1;
    if (ftruncate(fd, (off_t)len) != 0) return close(fd), 0;
  }
  void *p = MAP_FAILED;
  if (fstat(fd, &st) == 0 && st.st_size > 0) p = mmap(0, (size_t)st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (p == MAP_FAILED) return 0;
  file_size = (uint64_t)st.st_size;
  return (uint64_t)p;
}
int32_t host_file_new(void) { return file_new; }
// Has connecting a socket not wait. In C because fcntl takes any number of arguments, which Blood can't pass.
void host_dont_wait(int32_t s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK); }

// Seconds since 1970 on the local clock.
uint64_t host_local_seconds(void) {
  time_t t = time(0);
  struct tm tm;
  localtime_r(&t, &tm);
  return (uint64_t)t + (uint64_t)tm.tm_gmtoff;
}

// Worker threads for the rasteriser. They sleep when there is nothing to draw.
#include <pthread.h>
#include <stdatomic.h>
static pthread_mutex_t pool_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t pool_wake = PTHREAD_COND_INITIALIZER;
static atomic_int pool_sleepers;

uint64_t host_sync_load(uint64_t p) { return atomic_load_explicit((_Atomic uint64_t *)p, memory_order_acquire); }
void host_sync_store(uint64_t p, uint64_t v) { atomic_store_explicit((_Atomic uint64_t *)p, v, memory_order_release); }
void host_sync_pause(void) {
#if defined(__aarch64__)
  __asm__ volatile("isb");
#elif defined(__x86_64__)
  __asm__ volatile("pause");
#endif
}
// Stores `v` and wakes any worker waiting for the word at `p` to change.
void host_pool_post(uint64_t p, uint64_t v) {
  atomic_store((_Atomic uint64_t *)p, v);
  if (atomic_load(&pool_sleepers) == 0) return;
  pthread_mutex_lock(&pool_lock);
  pthread_cond_broadcast(&pool_wake);
  pthread_mutex_unlock(&pool_lock);
}
void host_pool_wait(uint64_t p, uint64_t seen) {
  pthread_mutex_lock(&pool_lock);
  atomic_fetch_add(&pool_sleepers, 1);
  while (atomic_load((_Atomic uint64_t *)p) == seen) pthread_cond_wait(&pool_wake, &pool_lock);
  atomic_fetch_sub(&pool_sleepers, 1);
  pthread_mutex_unlock(&pool_lock);
}

typedef void (*work_fn)(uint64_t queue, uint64_t mem, uint32_t index, uint32_t count);
struct work { work_fn run; uint64_t queue, mem; uint32_t index, count; };
static void *work_start(void *p) {
  struct work w = *(struct work *)p;
  free(p);
#if defined(__APPLE__)
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
  w.run(w.queue, w.mem, w.index, w.count);
  return 0;
}
int32_t host_pool_start(uint64_t run, uint64_t queue, uint64_t mem, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    struct work *w = malloc(sizeof *w);
    pthread_t t;
    if (!w) return 0;
    *w = (struct work){(work_fn)run, queue, mem, i, count};
    if (pthread_create(&t, 0, work_start, w) != 0) return free(w), 0;
    pthread_detach(t);
  }
  return 1;
}
uint32_t host_cpus(void) {
  long n = sysconf(_SC_NPROCESSORS_ONLN);
  return n < 1 ? 1 : (uint32_t)n;
}

// Makes a directory and those above it.
int32_t host_make_dir(const uint8_t *path, size_t n) {
  char name[4096];
  if (n == 0 || n >= sizeof name) return 0;
  memcpy(name, path, n);
  name[n] = 0;
  for (size_t i = 1; i <= n; i++) {
    if (name[i] != '/' && name[i] != 0) continue;
    char was = name[i];
    name[i] = 0;
    mkdir(name, 0755);
    name[i] = was;
  }
  struct stat st;
  return stat(name, &st) == 0 && S_ISDIR(st.st_mode);
}

// Writes a whole file, leaving the old one alone unless everything worked.
int32_t host_file_write(const uint8_t *path, size_t n, const uint8_t *b, size_t len) {
  char name[4096], tmp[4100];
  if (n >= sizeof name) return 0;
  memcpy(name, path, n);
  name[n] = 0;
  snprintf(tmp, sizeof tmp, "%s.new", name);
  FILE *f = fopen(tmp, "wb");
  if (!f) return 0;
  int ok = fwrite(b, 1, len, f) == len;
  ok &= fclose(f) == 0;
  return ok && rename(tmp, name) == 0;
}

// ---- Log and crash report ---------------------------------------------------------------------------
#include <dlfcn.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/ucontext.h>
static int log_fd = -1;
static uint64_t log_state, log_mem;

uint64_t host_millis(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}
void host_log_line(const uint8_t *s, size_t n) {
  if (log_fd < 0) return;
  char b[1024];
  if (n > sizeof b - 1) n = sizeof b - 1;
  memcpy(b, s, n);
  b[n] = '\n';
  (void)!write(log_fd, b, n + 1);
}
static void say(const char *f, ...) {
  char b[512];
  va_list a;
  va_start(a, f);
  int n = vsnprintf(b, sizeof b, f, a);
  va_end(a);
  if (n > 0) (void)!write(log_fd, b, n < (int)sizeof b ? (size_t)n : sizeof b - 1);
}

// Translated code touched guest memory that isn't there: carry on at the site's slow path, which knows
// what should happen, and remember the site so that it stops faulting. A site is a `tbnz w1 or wzr, #27`
// aimed at the slow path, a few words before the access (`jit.blood`).
static int guest_fault(uint64_t at, ucontext_t *u) {
#if defined(__aarch64__)
#if defined(__APPLE__)
  uint64_t pc = u->uc_mcontext->__ss.__pc;
#else
  uint64_t pc = u->uc_mcontext.pc;
#endif
  struct arena *a = 0;
  for (int k = 0; k < 8; k++)
    if (arenas[k].base && at - ((uint64_t)arenas[k].base + VIEW) < 2 * VIEW) a = &arenas[k];
  int ours = 0;
  for (int k = 0; k < 8; k++) ours |= pc - codes[k].at < codes[k].len;
  if (!a || !ours) return 0;
  for (uint64_t p = pc - 4; p > pc - 40; p -= 4) {
    uint32_t w = *(const uint32_t *)p;
    if ((w & 0xFFF80000) != 0x37D80000 || ((w & 31) != 1 && (w & 31) != 31)) continue;
    uint64_t slow = p + (uint64_t)((int64_t)((int32_t)(w << 13) >> 18) * 4);
#if defined(__APPLE__)
    u->uc_mcontext->__ss.__pc = slow;
#else
    u->uc_mcontext.pc = slow;
#endif
    if (a->faults < 256) a->site[a->faults++] = p << 8 | (pc - p);
    return 1;
  }
#endif
  return 0;
}

// Names of the game's functions, if the debugger has them (db_sym.blood): a count, then sorted {address, size, offset
// of the name}, then the names. A table is never freed, as a crash may be reading it.
static const uint32_t *_Atomic names;
void host_names(uint64_t table) { names = (const uint32_t *)table; }
// Writes `name+offset` and returns its length, 0 if there is no name. Safe in a signal handler.
int32_t host_name_of(uint32_t at, uint8_t *into, size_t room) {
  const uint32_t *t = names;
  if (!t || room < 16) return 0;
  uint32_t lo = 0, hi = t[0];
  while (lo < hi) {
    uint32_t mid = (lo + hi) / 2;
    if (t[2 + mid * 3] <= at) lo = mid + 1; else hi = mid;
  }
  for (int k = 0; k < 16 && lo > 0; k++) {
    const uint32_t *e = t + 2 + --lo * 3;
    uint32_t past = at - e[0];
    if (past && past >= e[1]) continue;
    const char *s = (const char *)t + e[2];
    size_t n = 0;
    while (s[n] && n < room - 12) { into[n] = (uint8_t)s[n]; n++; }
    if (past) {
      into[n++] = '+'; into[n++] = '0'; into[n++] = 'x';
      int shift = 28;
      while (!(past >> shift)) shift -= 4;
      for (; shift >= 0; shift -= 4) into[n++] = (uint8_t)"0123456789abcdef"[past >> shift & 15];
    }
    return (int32_t)n;
  }
  return 0;
}
// The clock that the profiler's code reads (CNTVCT_EL0), or how often that counts in a second.
uint64_t host_ticks(int32_t rate) {
  uint64_t v = 0;
#if defined(__aarch64__)
  if (rate) __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(v));
  else __asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(v));
#endif
  return v;
}

static struct sigaction before[32];
static void on_crash(int sig, siginfo_t *info, void *context) {
  static volatile sig_atomic_t again;
  if ((sig == SIGSEGV || sig == SIGBUS) && guest_fault((uint64_t)info->si_addr, context)) return;
  if (!again && log_fd >= 0) {
    again = 1;
    ucontext_t *u = context;
#if defined(__APPLE__)
    uint64_t pc = u->uc_mcontext->__ss.__pc, lr = u->uc_mcontext->__ss.__lr;
    const uint64_t *x = (const uint64_t *)u->uc_mcontext->__ss.__x;
#else
    uint64_t pc = u->uc_mcontext.pc, lr = u->uc_mcontext.regs[30];
    const uint64_t *x = (const uint64_t *)u->uc_mcontext.regs;
#endif
    uint64_t at = (uint64_t)info->si_addr;
    say("CRASH: signal %d at host address %llx\n", sig, (unsigned long long)at);
    if (at >= log_mem && at < log_mem + 3 * VIEW)
      say("  that is address %08llx in the game's memory, view %d\n", (unsigned long long)((at - log_mem) % VIEW), (int)((at - log_mem) / VIEW));
    Dl_info d;
    if (dladdr((void *)pc, &d) && d.dli_fbase)
      say("  in the emulator, at +%llx (%s), called from +%llx\n", (unsigned long long)(pc - (uint64_t)d.dli_fbase), d.dli_sname ? d.dli_sname : "?",
          (unsigned long long)(lr - (uint64_t)d.dli_fbase));
    else say("  in translated code, host pc %llx\n", (unsigned long long)pc);
    for (int k = 0; k < 28; k += 4)
      say("  x%-2d %016llx %016llx %016llx %016llx\n", k, (unsigned long long)x[k], (unsigned long long)x[k + 1], (unsigned long long)x[k + 2], (unsigned long long)x[k + 3]);
    // Offsets from state.blood. Translated code keeps some registers elsewhere, so these can lag a little.
    const uint32_t *g = (const uint32_t *)log_state;
    say("  game: pc near %08x lr %08x ctr %08x msr %08x\n", g[0x2C0 / 4], g[0x2D0 / 4], g[0x2D4 / 4], g[0x2D8 / 4]);
    uint8_t name[200];
    for (int k = 0; k < 2; k++) {
      int32_t n = host_name_of(g[k ? 0x2D0 / 4 : 0x2C0 / 4], name, sizeof name);
      if (n > 0) say("  %s in %.*s\n", k ? "lr" : "pc", (int)n, name);
    }
    for (int k = 0; k < 32; k += 8)
      say("  r%-2d %08x %08x %08x %08x %08x %08x %08x %08x\n", k, g[k], g[k + 1], g[k + 2], g[k + 3], g[k + 4], g[k + 5], g[k + 6], g[k + 7]);
    fsync(log_fd);
  }
  // Let the system report it too.
  sigaction(sig, &before[sig], 0);
}

static void catch_signal(int sig) {
  static int done[32];
  if (done[sig]) return;
  done[sig] = 1;
  struct sigaction a = {.sa_sigaction = on_crash, .sa_flags = SA_SIGINFO | SA_ONSTACK};
  sigaction(sig, &a, &before[sig]);
}
static void catch_faults(void) {
  catch_signal(SIGSEGV);
  catch_signal(SIGBUS);
}

// Starts the log, keeping the one before it as NAME.old, and reports crashes to it.
void host_log_open(const uint8_t *path, size_t n, uint64_t state, uint64_t mem) {
  char name[4096], old[4104];
  if (n >= sizeof name) return;
  memcpy(name, path, n);
  name[n] = 0;
  snprintf(old, sizeof old, "%s.old", name);
  rename(name, old);
  log_fd = open(name, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
  if (log_fd < 0) return;
  log_state = state, log_mem = mem;
  static char stack[65536];
  stack_t s = {.ss_sp = stack, .ss_size = sizeof stack};
  sigaltstack(&s, 0);
  static const int which[] = {SIGSEGV, SIGBUS, SIGILL, SIGTRAP, SIGABRT, SIGFPE};
  for (unsigned k = 0; k < sizeof which / sizeof *which; k++) catch_signal(which[k]);
}
