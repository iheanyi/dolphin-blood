// Just enough of Dolphin around its unchanged AudioCommon/Mixer.cpp to run it by itself. See mixer.cpp.
#pragma once
#include <cstddef>
#include <functional>
#include <string>
#include "Common/CommonTypes.h"
#define INFO_LOG_FMT(...) (void)0
#define NOTICE_LOG_FMT(...) (void)0
#define WARN_LOG_FMT(...) (void)0
#define ERROR_LOG_FMT(...) (void)0
#define ASSERT(...) (void)0
#define ASSERT_MSG(...) (void)0
#define DEBUG_ASSERT(...) (void)0
#define DEBUG_ASSERT_MSG(...) (void)0
struct PointerWrap { template <typename T> void Do(T&) {} };
struct WaveFileWriter {
  bool Start(const std::string&, u32) { return false; }
  void Stop() {}
  void SetSkipSilence(bool) {}
  void AddStereoSamplesBE(const short*, u32, s32, int, int) {}
};
namespace AudioCommon {
enum class DPL2Quality { Lowest, Low, High, Highest };
struct SurroundDecoder {
  SurroundDecoder(u32, u32) {}
  size_t QueryFramesNeededForSurroundOutput(size_t) { return 0; }
  void PutFrames(const short*, size_t) {}
  void ReceiveFrames(float*, size_t) {}
};
}
namespace Config {
template <typename T> struct Info { T value; };
template <typename T> T Get(const Info<T>& i) { return i.value; }
using ConfigChangedCallbackID = int;
inline std::function<void()> changed;
inline int AddConfigChangedCallback(std::function<void()> f) { changed = f; return 0; }
inline void RemoveConfigChangedCallback(int) {}
constexpr int GBA_SPEAKER_COUNT = 4;
inline Info<AudioCommon::DPL2Quality> MAIN_DPL2_QUALITY{AudioCommon::DPL2Quality::High};
inline Info<float> MAIN_EMULATION_SPEED{1.0f};
inline Info<bool> MAIN_AUDIO_PRESERVE_PITCH{false}, MAIN_AUDIO_FILL_GAPS{true}, MAIN_WIIMOTE_AUDIO_ROUTING_ENABLED{false},
    MAIN_GBA_AUDIO_ROUTING_ENABLED{false}, MAIN_WIIMOTE_ENABLE_SPEAKER{false};
inline Info<int> MAIN_AUDIO_BUFFER_SIZE{80};
inline Info<bool> MAIN_WIIMOTE_AUDIO_OUTPUT_ENABLED[4]{}, MAIN_GBA_AUDIO_OUTPUT_ENABLED[4]{};
}
namespace Core {
struct System { static System& GetInstance() { static System s; return s; } };
enum class State { Paused, Running };
inline State state = State::Running;
inline State GetState(System&) { return state; }
}
