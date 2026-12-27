// A window of Android's that no one sees.
#pragma once
#include <jni.h>
#include <stdint.h>
#include <time.h>
typedef struct ANativeWindow ANativeWindow;
typedef struct { int32_t width, height, stride, format; void *bits; } ANativeWindow_Buffer;
enum { WINDOW_FORMAT_RGBX_8888 = 2 };
static uint32_t no_screen[1024 * 1024];
static int32_t no_wide, no_high;
// The number the Vulkan renderer has for a window that shows nothing, too.
static inline ANativeWindow *ANativeWindow_fromSurface(JNIEnv *e, jobject s) { return (ANativeWindow *)1; }
static inline void ANativeWindow_release(ANativeWindow *w) {}
static inline void ANativeWindow_setBuffersGeometry(ANativeWindow *w, int32_t wide, int32_t high, int f) { no_wide = wide, no_high = high; }
static inline int ANativeWindow_lock(ANativeWindow *w, ANativeWindow_Buffer *b, void *r) { *b = (ANativeWindow_Buffer){no_wide, no_high, 1024, 2, no_screen}; return no_wide > 1024 || no_high > 1024; }
static inline void ANativeWindow_unlockAndPost(ANativeWindow *w) {}
// Linux has this; here a field takes a millisecond.
#define TIMER_ABSTIME 1
static inline int clock_nanosleep(clockid_t c, int flags, const struct timespec *t, void *r) { struct timespec ms = {0, 1000000}; return nanosleep(&ms, 0); }
