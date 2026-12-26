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

uint64_t host_code_map(uint64_t len) {
#if defined(__APPLE__)
  void *p = mmap(0, len, 7, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
#else
  void *p = mmap(0, len, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
  return p == MAP_FAILED ? 0 : (uint64_t)p;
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
  void *p = mmap(0, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  return p == MAP_FAILED ? 0 : (uint64_t)p;
}

// Reserves the 4 GiB guest address space and maps RAM at its real-mode, cached and uncached
// addresses, plus the locked cache. Everything else faults.
uint64_t host_arena(uint64_t ram) {
#if defined(__APPLE__)
  char name[] = "/tmp/gekko-ram-XXXXXX";
  int fd = mkstemp(name);
  if (fd >= 0) unlink(name);
#else
  int fd = (int)syscall(SYS_memfd_create, "gekko-ram", 0);
#endif
  if (fd < 0 || ftruncate(fd, (off_t)ram) != 0) return 0;
  char *base = mmap(0, 0x100010000ull, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
  if (base == MAP_FAILED) return 0;
  static const uint64_t at[] = {0x00000000ull, 0x80000000ull, 0xC0000000ull};
  for (int i = 0; i < 3; i++)
    if (mmap(base + at[i], ram, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) == MAP_FAILED) return 0;
  // The GPU reads physical memory without bounds checks; past the end of RAM it sees zeros.
  if (mmap(base + ram, 0x1000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) == MAP_FAILED) return 0;
  if (mmap(base + 0xE0000000ull, 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) == MAP_FAILED)
    return 0;
  close(fd);
  return (uint64_t)base;
}

void host_copy_in(uint64_t dst, const uint8_t *src, size_t n) { __builtin_memcpy((void *)dst, src, n); }
void host_log(uint64_t p, uint64_t n) {
  fwrite((void *)p, 1, n, stdout);
  fflush(stdout);
}

// Maps a file read-only. Returns its address (0 on failure) and leaves its size for host_file_size.
static uint64_t file_size;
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
static int32_t file_new;
uint64_t host_card_map(const uint8_t *path, size_t n, uint64_t len) {
  char name[4096];
  struct stat st;
  if (n >= sizeof name) return 0;
  memcpy(name, path, n);
  name[n] = 0;
  file_new = 0;
  int fd = open(name, O_RDWR);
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
