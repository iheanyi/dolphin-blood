// Android's sound, as far as the app uses it. There is no microphone; the output is in ../aaudio.c.
#pragma once
#include <stdint.h>
typedef struct AAudioStream AAudioStream;
typedef struct AAudioStreamBuilder AAudioStreamBuilder;
typedef int32_t aaudio_result_t;
typedef int32_t (*AAudioStream_dataCallback)(AAudioStream *s, void *user, void *frames, int32_t n);
enum { AAUDIO_OK, AAUDIO_FORMAT_PCM_I16 = 1, AAUDIO_DIRECTION_INPUT = 1, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY = 12, AAUDIO_USAGE_GAME = 14 };
enum { AAUDIO_STREAM_STATE_OPEN = 2, AAUDIO_STREAM_STATE_STARTED = 4, AAUDIO_STREAM_STATE_PAUSING = 5, AAUDIO_STREAM_STATE_PAUSED = 6, AAUDIO_STREAM_STATE_DISCONNECTED = 13 };
enum { AAUDIO_ERROR_DISCONNECTED = -899, AAUDIO_ERROR_INVALID_STATE = -895 };
aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **b);
void AAudioStreamBuilder_setDirection(AAudioStreamBuilder *b, int32_t v);
void AAudioStreamBuilder_setFormat(AAudioStreamBuilder *b, int32_t v);
void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder *b, int32_t v);
void AAudioStreamBuilder_setSampleRate(AAudioStreamBuilder *b, int32_t v);
void AAudioStreamBuilder_setPerformanceMode(AAudioStreamBuilder *b, int32_t v);
void AAudioStreamBuilder_setUsage(AAudioStreamBuilder *b, int32_t v);
void AAudioStreamBuilder_setDataCallback(AAudioStreamBuilder *b, AAudioStream_dataCallback f, void *user);
aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *b, AAudioStream **s);
aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder *b);
aaudio_result_t AAudioStream_requestStart(AAudioStream *s);
aaudio_result_t AAudioStream_requestPause(AAudioStream *s);
aaudio_result_t AAudioStream_close(AAudioStream *s);
int32_t AAudioStream_getState(AAudioStream *s);
int32_t AAudioStream_getSampleRate(AAudioStream *s);
int32_t AAudioStream_getFramesPerBurst(AAudioStream *s);
int32_t AAudioStream_getXRunCount(AAudioStream *s);
aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream *s, int32_t n);
aaudio_result_t AAudioStream_read(AAudioStream *s, void *p, int32_t n, int64_t timeout);
