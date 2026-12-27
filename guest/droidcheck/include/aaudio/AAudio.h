// Android's sound, as on a device that has none.
#pragma once
#include <stdint.h>
typedef struct AAudioStream AAudioStream;
typedef struct AAudioStreamBuilder AAudioStreamBuilder;
typedef int32_t aaudio_result_t;
enum { AAUDIO_OK, AAUDIO_STREAM_STATE_DISCONNECTED = 13, AAUDIO_FORMAT_PCM_I16 = 1, AAUDIO_DIRECTION_INPUT = 1 };
static inline aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **b) { return -1; }
static inline aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *b, AAudioStream **s) { return -1; }
static inline int AAudioStream_getState(AAudioStream *s) { return 0; }
static inline int64_t AAudioStream_write(AAudioStream *s, const void *p, int32_t n, int64_t t) { return 0; }
static inline aaudio_result_t AAudioStream_read(AAudioStream *s, void *p, int32_t n, int64_t t) { return 0; }
#define AAudioStreamBuilder_setDirection(b, v) (void)0
#define AAudioStream_close(s) (void)0
#define AAudioStreamBuilder_setFormat(b, v) (void)0
#define AAudioStreamBuilder_setChannelCount(b, v) (void)0
#define AAudioStreamBuilder_setSampleRate(b, v) (void)0
#define AAudioStreamBuilder_setBufferCapacityInFrames(b, v) (void)0
#define AAudioStreamBuilder_delete(b) (void)0
#define AAudioStream_setBufferSizeInFrames(s, v) (void)0
#define AAudioStream_requestStart(s) (void)0
