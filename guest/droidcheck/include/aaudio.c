// An output that plays to nobody, on a thread of its own as Android's. The file named by DROIDCHECK_SOUND, if there is one,
// shows what it does to Check.java and takes orders from there: see `struct seen`. Without it no output can be had.
#include <aaudio/AAudio.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

enum { BURST = 192, RATE = 44100 };  // not the rate that is asked for

/// Little-endian numbers of 32 bits; Check.java counts them as here.
struct seen {
  _Atomic int32_t opened, closed, state, asked, played, sounding, starts, refused, size;
  // Orders: unplug the output (it takes that back), and how often it ran dry.
  _Atomic int32_t unplug, late;
};
struct AAudioStreamBuilder { int32_t in, format, channels, rate, mode, usage; AAudioStream_dataCallback f; void *user; };
struct AAudioStream { AAudioStream_dataCallback f; void *user; pthread_t thread; _Atomic int32_t state, over; };

static struct seen *seen(void) {
  static struct seen *at;
  const char *name = getenv("DROIDCHECK_SOUND");
  if (at || !name) return at;
  int fd = open(name, O_RDWR);
  void *p = fd < 0 ? MAP_FAILED : mmap(0, sizeof *at, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (fd >= 0) close(fd);
  return at = p == MAP_FAILED ? 0 : p;
}
static void set(AAudioStream *s, int32_t state) { s->state = seen()->state = state; }

static void *play(void *p) {
  AAudioStream *s = p;
  int16_t frames[BURST * 2];
  int resting = 0;
  while (!s->over) {
    nanosleep(&(struct timespec){0, 1000000000ll * BURST / RATE}, 0);
    if (seen()->unplug) seen()->unplug = 0, set(s, AAUDIO_STREAM_STATE_DISCONNECTED);
    // Coming to rest takes a while.
    if (s->state != AAUDIO_STREAM_STATE_PAUSING) resting = 0;
    else if (++resting > 20) set(s, AAUDIO_STREAM_STATE_PAUSED);
    if (s->state != AAUDIO_STREAM_STATE_STARTED) continue;
    for (int k = 0; k < BURST * 2; k++) frames[k] = 0x5555;
    if (s->f(s, s->user, frames, BURST)) break;
    int n = 0;
    for (int k = 0; k < BURST; k++) n += frames[k * 2] || frames[k * 2 + 1];
    seen()->played += BURST;
    seen()->sounding += n;
  }
  return 0;
}

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **b) { return (*b = calloc(1, sizeof **b)) ? 0 : -1; }
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder *b) { free(b); return 0; }
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder *b, int32_t v) { b->in = v; }
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder *b, int32_t v) { b->format = v; }
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder *b, int32_t v) { b->channels = v; }
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder *b, int32_t v) { b->rate = v; }
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder *b, int32_t v) { b->mode = v; }
void AAudioStreamBuilder_setUsage(AAudioStreamBuilder *b, int32_t v) { b->usage = v; }
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *b, AAudioStream_dataCallback f, void *user) { b->f = f, b->user = user; }
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *b, AAudioStream **out) {
  if (b->in || !b->f || !seen()) return -1;
  AAudioStream *s = calloc(1, sizeof *s);
  s->f = b->f, s->user = b->user;
  seen()->asked = b->format == AAUDIO_FORMAT_PCM_I16 && b->channels == 2 && b->rate == 48000 && b->mode == AAUDIO_PERFORMANCE_MODE_LOW_LATENCY && b->usage == AAUDIO_USAGE_GAME;
  seen()->opened++;
  set(s, AAUDIO_STREAM_STATE_OPEN);
  pthread_create(&s->thread, 0, play, s);
  *out = s;
  return 0;
}
aaudio_result_t AAudioStream_requestStart(AAudioStream *s) {
  if (s->state != AAUDIO_STREAM_STATE_OPEN && s->state != AAUDIO_STREAM_STATE_PAUSED) { seen()->refused++; return AAUDIO_ERROR_INVALID_STATE; }
  seen()->starts++;
  set(s, AAUDIO_STREAM_STATE_STARTED);
  return 0;
}
aaudio_result_t AAudioStream_requestPause(AAudioStream *s) {
  if (s->state != AAUDIO_STREAM_STATE_STARTED) return AAUDIO_ERROR_INVALID_STATE;
  set(s, AAUDIO_STREAM_STATE_PAUSING);
  return 0;
}
aaudio_result_t AAudioStream_close(AAudioStream *s) {
  s->over = 1;
  pthread_join(s->thread, 0);
  free(s);
  seen()->closed++;
  return 0;
}
int32_t AAudioStream_getState(AAudioStream *s) { return s->state; }
int32_t AAudioStream_getSampleRate(AAudioStream *s) { return RATE; }
int32_t AAudioStream_getFramesPerBurst(AAudioStream *s) { return BURST; }
int32_t AAudioStream_getXRunCount(AAudioStream *s) { return seen()->late; }
aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream *s, int32_t n) { return seen()->size = n; }
aaudio_result_t AAudioStream_read(AAudioStream *s, void *p, int32_t n, int64_t timeout) { return 0; }
