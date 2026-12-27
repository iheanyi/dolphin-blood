// Android's log; what matters of it reaches Java, too.
#pragma once
enum { ANDROID_LOG_INFO = 4 };
#define __android_log_print(level, tag, ...) (void)0
