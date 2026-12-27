// The Android side of the app: window, sound, input and the Java natives.
#include <aaudio/AAudio.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern int32_t gekko_run(const uint8_t *path, size_t, const uint8_t *saves, size_t, const uint8_t *name, size_t, int32_t pal, int32_t renderer, int32_t scale);

// What Java asks for without a game: see `app` in main.blood. The answer comes through front_answer.
extern void gekko_app(int32_t what, const uint8_t *path, size_t, const uint8_t *data, size_t, int32_t n);

static JavaVM *vm;
static jobject screen;  // the GameActivity
static jmethodID m_say, m_rumble, m_want_disc, m_shape;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static ANativeWindow *window;
static int win_w, win_h;
static int view_w, view_h, moved;  // the size on the screen, and whether it changed since the machine last asked
static uint32_t pads[4][3] = {{1, 0x00808080u, 0x80800000u}};
// Buttons touched since the machine last looked, so that a tap shorter than a field still counts.
static uint32_t tapped[4];
static uint32_t asked;
static int paused, resting, fast;  // resting: the machine was told that it is paused
static uint8_t keys[256];
static int options[4];  // language, component cable, interpreted sound, vertices on the processor
static int next_disc = -1;  // the file of the disc to change to
static pthread_t runner;
static int running;

static JNIEnv *env_here(void) {
  JNIEnv *e = 0;
  if ((*vm)->GetEnv(vm, (void **)&e, JNI_VERSION_1_6) != JNI_OK) (*vm)->AttachCurrentThread(vm, &e, 0);
  return e;
}

// ---- Called by the machine -------------------------------------------------------------------------

uint32_t front_poll(uint64_t out) {
  pthread_mutex_lock(&lock);
  if (paused && !resting) {
    resting = 1;
    pthread_mutex_unlock(&lock);
    return 128;
  }
  while (paused && !(asked & 1)) pthread_cond_wait(&changed, &lock);
  memcpy((void *)out, pads, sizeof pads);
  for (int k = 0; k < 4; k++) ((uint32_t *)out)[k * 3 + 1] |= tapped[k], tapped[k] = 0;
  uint32_t a = asked | (fast ? 16 : 0);
  resting = 0;
  asked &= 1;
  pthread_mutex_unlock(&lock);
  return a;
}

void front_rumble(uint32_t port, int32_t on) {
  static int32_t was[4];
  if (was[port] == on) return;
  was[port] = on;
  JNIEnv *e = env_here();
  (*e)->CallVoidMethod(e, screen, m_rumble, (jint)port, (jboolean)(on != 0));
}

void front_say(const uint8_t *s, size_t n) {
  char b[256];
  if (n > 255) n = 255;
  memcpy(b, s, n);
  b[n] = 0;
  __android_log_print(ANDROID_LOG_INFO, "dolphin-blood", "%s", b);
  JNIEnv *e = env_here();
  jstring t = (*e)->NewStringUTF(e, b);
  (*e)->CallVoidMethod(e, screen, m_say, t);
  (*e)->DeleteLocalRef(e, t);
}

int32_t front_option(uint32_t k) { return options[k]; }
int32_t front_disc(void) {
  pthread_mutex_lock(&lock);
  int fd = next_disc;
  pthread_mutex_unlock(&lock);
  return fd;
}
void front_want_disc(uint32_t now) {
  JNIEnv *e = env_here();
  (*e)->CallVoidMethod(e, screen, m_want_disc, (jint)now);
}
void front_shape(float across) {
  static float was;
  if (across == was) return;
  was = across;
  JNIEnv *e = env_here();
  (*e)->CallVoidMethod(e, screen, m_shape, (jfloat)across);
}
static _Thread_local uint8_t *answer;
static _Thread_local size_t answer_len;
void front_answer(const uint8_t *b, size_t n) {
  free(answer);
  answer = malloc(n + 1);
  answer_len = n;
  if (answer) memcpy(answer, b, n);
}

static inline uint32_t clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)v; }
void front_present(uint64_t pixels, uint32_t w, uint32_t h, uint32_t stride) {
  pthread_mutex_lock(&lock);
  if (window) {
    if (win_w != (int)w || win_h != (int)h) {
      ANativeWindow_setBuffersGeometry(window, (int)w, (int)h, WINDOW_FORMAT_RGBX_8888);
      win_w = (int)w, win_h = (int)h;
    }
    ANativeWindow_Buffer b;
    if (ANativeWindow_lock(window, &b, 0) == 0) {
      uint32_t rows = h < (uint32_t)b.height ? h : (uint32_t)b.height, cols = w < (uint32_t)b.width ? w : (uint32_t)b.width;
      for (uint32_t y = 0; y < rows; y++) {
        const uint8_t *s = (const uint8_t *)pixels + (size_t)y * stride;
        uint32_t *d = (uint32_t *)b.bits + (size_t)y * (size_t)b.stride;
        for (uint32_t x = 0; x + 1 < cols; x += 2, s += 4) {
          int u = s[1] - 128, v = s[3] - 128, r = 409 * v + 128, g = -100 * u - 208 * v + 128, bl = 516 * u + 128;
          int y0 = 298 * (s[0] - 16), y1 = 298 * (s[2] - 16);
          d[x] = 0xFF000000u | clip((y0 + bl) >> 8) << 16 | clip((y0 + g) >> 8) << 8 | clip((y0 + r) >> 8);
          d[x + 1] = 0xFF000000u | clip((y1 + bl) >> 8) << 16 | clip((y1 + g) >> 8) << 8 | clip((y1 + r) >> 8);
        }
      }
      ANativeWindow_unlockAndPost(window);
    }
  }
  pthread_mutex_unlock(&lock);
}

// The window for the hardware renderer, or 0. It stays until `front_window_done`, without holding up the controls.
static pthread_mutex_t drawing = PTHREAD_MUTEX_INITIALIZER;
uint64_t front_window(void) {
  pthread_mutex_lock(&drawing);
  return (uint64_t)window;
}
int32_t front_window_moved(void) {
  pthread_mutex_lock(&lock);
  int m = moved;
  moved = 0;
  pthread_mutex_unlock(&lock);
  return m;
}
void front_window_done(void) { pthread_mutex_unlock(&drawing); }

struct source { AAudioStream *s; uint32_t rate; };
static struct source sources[2];
void front_sound(uint32_t k, uint64_t frames, uint32_t n, uint32_t rate) {
  struct source *o = &sources[k & 1];
  if (o->s && (o->rate != rate || AAudioStream_getState(o->s) == AAUDIO_STREAM_STATE_DISCONNECTED)) {
    AAudioStream_close(o->s);
    o->s = 0;
  }
  if (!o->s) {
    AAudioStreamBuilder *b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, (int32_t)rate);
    AAudioStreamBuilder_setBufferCapacityInFrames(b, 6000);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &o->s);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) { o->s = 0; return; }
    o->rate = rate;
    AAudioStream_setBufferSizeInFrames(o->s, 4000);
    AAudioStream_requestStart(o->s);
  }
  // What doesn't fit is dropped, so sound never falls behind the picture.
  AAudioStream_write(o->s, (const void *)frames, (int32_t)n, 0);
}

uint64_t front_keys(void) { return (uint64_t)keys; }

// Has the microphone on at `rate`, or off if that is 0; returns how many samples it put at `to`.
uint32_t front_listen(uint32_t rate, uint64_t to, uint32_t most) {
  static struct source mic;
  static int wait;
  if (mic.s && (mic.rate != rate || AAudioStream_getState(mic.s) == AAUDIO_STREAM_STATE_DISCONNECTED)) {
    AAudioStream_close(mic.s);
    mic.s = 0;
  }
  if (!rate) return wait = 0;
  if (!mic.s) {
    // Without the permission it can't be had; that may come later.
    if (wait-- > 0) return 0;
    wait = 60;
    AAudioStreamBuilder *b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return 0;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 1);
    AAudioStreamBuilder_setSampleRate(b, (int32_t)rate);
    aaudio_result_t r = AAudioStreamBuilder_openStream(b, &mic.s);
    AAudioStreamBuilder_delete(b);
    if (r != AAUDIO_OK) { mic.s = 0; return 0; }
    mic.rate = rate;
    AAudioStream_requestStart(mic.s);
  }
  aaudio_result_t n = AAudioStream_read(mic.s, (void *)to, (int32_t)most, 0);
  return n > 0 ? (uint32_t)n : 0;
}

static int64_t now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000ll + t.tv_nsec;
}
// Waits out a field that should take `ns`, or returns 1 if it is already late.
int32_t front_pace(uint64_t ns) {
  static int64_t due;
  static int fields;
  static int64_t since;
  int64_t now = now_ns();
  if (++fields == 300) {
    __android_log_print(ANDROID_LOG_INFO, "dolphin-blood", "300 fields in %lld ms", (long long)((now - since) / 1000000));
    fields = 0;
  }
  if (fields == 0 || since == 0) since = now;
  due += (int64_t)ns;
  if (ns == 0 || now > due + 100000000) { due = now; return ns == 0 ? 0 : 1; }
  if (now > due) return now > due + 16000000;
  struct timespec t = {(due) / 1000000000, (due) % 1000000000};
  clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, 0);
  return 0;
}

// ---- Called by Java --------------------------------------------------------------------------------

struct job { char *path, *saves, *name; int pal, renderer, scale; };
static void *run_job(void *p) {
  struct job *j = p;
  env_here();
  gekko_run((uint8_t *)j->path, strlen(j->path), (uint8_t *)j->saves, strlen(j->saves), (uint8_t *)j->name, strlen(j->name), j->pal, j->renderer, j->scale);
  (*vm)->DetachCurrentThread(vm);
  return 0;
}
static char *text(JNIEnv *e, jstring s) {
  const char *c = (*e)->GetStringUTFChars(e, s, 0);
  char *r = strdup(c);
  (*e)->ReleaseStringUTFChars(e, s, c);
  return r;
}
// `renderer` is 0 for software, 1 for OpenGL and 2 for OpenGL that never waits for the GPU's pictures.
static void j_start(JNIEnv *e, jobject self, jstring path, jstring saves, jstring name, jboolean pal, jint renderer, jint scale) {
  if (running) return;
  screen = (*e)->NewGlobalRef(e, self);
  jclass k = (*e)->GetObjectClass(e, self);
  m_say = (*e)->GetMethodID(e, k, "say", "(Ljava/lang/String;)V");
  m_rumble = (*e)->GetMethodID(e, k, "rumble", "(IZ)V");
  m_want_disc = (*e)->GetMethodID(e, k, "wantDisc", "(I)V");
  m_shape = (*e)->GetMethodID(e, k, "shape", "(F)V");
  struct job *j = malloc(sizeof *j);
  *j = (struct job){text(e, path), text(e, saves), text(e, name), pal, renderer, scale};
  pthread_attr_t a;
  pthread_attr_init(&a);
  pthread_attr_setstacksize(&a, 8 << 20);
  running = pthread_create(&runner, &a, run_job, j) == 0;
}
static void j_stop(JNIEnv *e, jobject self) {
  pthread_mutex_lock(&lock);
  asked |= 1;
  pthread_cond_broadcast(&changed);
  pthread_mutex_unlock(&lock);
  if (running) pthread_join(runner, 0);
  running = 0;
}
static void j_surface(JNIEnv *e, jobject self, jobject s) {
  pthread_mutex_lock(&drawing);
  pthread_mutex_lock(&lock);
  if (window) ANativeWindow_release(window);
  window = s ? ANativeWindow_fromSurface(e, s) : 0;
  win_w = win_h = 0;
  pthread_mutex_unlock(&lock);
  pthread_mutex_unlock(&drawing);
}
static void j_resized(JNIEnv *e, jobject self, jint w, jint h) {
  pthread_mutex_lock(&lock);
  if (view_w && (w != view_w || h != view_h)) moved = 1;
  view_w = w, view_h = h;
  pthread_mutex_unlock(&lock);
}
static void j_pad(JNIEnv *e, jobject self, jint port, jboolean there, jint hi, jint lo) {
  pthread_mutex_lock(&lock);
  uint32_t *p = pads[port & 3];
  p[0] = there, p[1] = (uint32_t)hi, p[2] = (uint32_t)lo;
  tapped[port & 3] |= (uint32_t)hi & 0x1f7f0000u;
  pthread_mutex_unlock(&lock);
}
static void j_ask(JNIEnv *e, jobject self, jint what) {
  pthread_mutex_lock(&lock);
  asked |= (uint32_t)what & ~1u;
  pthread_mutex_unlock(&lock);
}
static void j_pause(JNIEnv *e, jobject self, jboolean on) {
  pthread_mutex_lock(&lock);
  paused = on;
  pthread_cond_broadcast(&changed);
  pthread_mutex_unlock(&lock);
}
static void j_key(JNIEnv *e, jobject self, jint scan, jboolean down) { keys[scan & 255] = down; }
static void j_fast(JNIEnv *e, jobject self, jboolean on) { fast = on; }
static void j_options(JNIEnv *e, jobject self, jint language, jboolean component, jboolean lle, jboolean vertices) {
  options[0] = language, options[1] = component, options[2] = lle, options[3] = vertices;
}
static void j_disc(JNIEnv *e, jobject self, jint fd) {
  pthread_mutex_lock(&lock);
  next_disc = fd;
  asked |= 64;
  pthread_mutex_unlock(&lock);
}
static jbyteArray j_call(JNIEnv *e, jclass self, jint what, jstring path, jbyteArray data, jint n) {
  char *p = text(e, path);
  jsize len = data ? (*e)->GetArrayLength(e, data) : 0;
  uint8_t *b = malloc((size_t)len + 1);
  if (len) (*e)->GetByteArrayRegion(e, data, 0, len, (jbyte *)b);
  gekko_app(what, (uint8_t *)p, strlen(p), b, (size_t)len, n);
  free(b);
  free(p);
  jbyteArray r = 0;
  if (answer && (r = (*e)->NewByteArray(e, (jsize)answer_len))) (*e)->SetByteArrayRegion(e, r, 0, (jsize)answer_len, (jbyte *)answer);
  free(answer);
  answer = 0;
  return r;
}

int32_t front_on_load(uint64_t v) {
  vm = (JavaVM *)v;
  JNIEnv *e;
  if ((*vm)->GetEnv(vm, (void **)&e, JNI_VERSION_1_6) != JNI_OK) return -1;
  static const JNINativeMethod m[] = {
      {"start", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZII)V", j_start}, {"stop", "()V", j_stop},
      {"surface", "(Landroid/view/Surface;)V", j_surface}, {"resized", "(II)V", j_resized}, {"pad", "(IZII)V", j_pad},
      {"ask", "(I)V", j_ask}, {"pause", "(Z)V", j_pause}, {"fast", "(Z)V", j_fast},
      {"options", "(IZZZ)V", j_options}, {"disc", "(I)V", j_disc}, {"key", "(IZ)V", j_key}};
  jclass k = (*e)->FindClass(e, "org/dolphinblood/GameActivity");
  if (!k || (*e)->RegisterNatives(e, k, m, sizeof m / sizeof *m) != 0) return -1;
  static const JNINativeMethod call = {"call", "(ILjava/lang/String;[BI)[B", j_call};
  k = (*e)->FindClass(e, "org/dolphinblood/Core");
  if (!k || (*e)->RegisterNatives(e, k, &call, 1) != 0) return -1;
  return JNI_VERSION_1_6;
}
