// Runs Dolphin's mixer on a sound file, on the schedule of `au_perform_file` in core/src/stretch.blood.
// mixer IN.wav OUT.wav SPEED[,SPEED...] [NAME=NUMBER]...: the names are those of `gekko --sound`.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>
#include "stubs.h"
#include "AudioCommon/Mixer.h"

static std::vector<u8> read(const std::string& name) {
  std::vector<u8> b;
  if (FILE* f = fopen(name.c_str(), "rb")) {
    for (int c; (c = fgetc(f)) != EOF;) b.push_back((u8)c);
    fclose(f);
  }
  return b;
}

int main(int argc, char** argv) {
  const std::vector<u8> in = read(argv[1]), disc = read(std::string(argv[1]) + ".disc.wav");
  std::vector<u64> speeds;
  std::stringstream list(argv[3]);
  for (std::string s; std::getline(list, s, ',');) speeds.push_back(strtoull(s.c_str(), 0, 10));
  for (int k = 4; k < argc; k++) {
    const char* e = strchr(argv[k], '=');
    const std::string name(argv[k], (size_t)(e - argv[k]));
    const int v = atoi(e + 1);
    if (name == "buffer") Config::MAIN_AUDIO_BUFFER_SIZE.value = v;
    else if (name == "fill") Config::MAIN_AUDIO_FILL_GAPS.value = v;
    else if (name == "pitch") Config::MAIN_AUDIO_PRESERVE_PITCH.value = v;
    else if (name == "limit") Config::MAIN_EMULATION_SPEED.value = (float)v / 100.0f;
    else if (name == "running") Core::state = v ? Core::State::Running : Core::State::Paused;
    else return fprintf(stderr, "no setting %s\n", name.c_str()), 2;
  }
  static Mixer mixer(48000);
  const bool slow = *(const u32*)&in[24] != 48000;
  mixer.SetDMAInputSampleRateDivisor(slow ? 3372 : 2248);
  mixer.SetStreamInputSampleRateDivisor(2248);
  std::vector<s16> out;
  const u64 field = 8108100;
  u64 owed = 0;
  for (u64 n = 1;; n++) {
    bool over = false;
    for (int side = 0; side < 2 && !over; side++) {
      const u64 per = side == 0 && slow ? 15174 : 10116;
      std::vector<s16> be;
      for (u64 k = (n - 1) * field / per; k < n * field / per; k++) {
        const std::vector<u8>& from = side ? disc : in;
        const u64 at = 44 + k * 4;
        s16 l = 0, r = 0;
        if (at + 4 <= from.size()) memcpy(&l, &from[at], 2), memcpy(&r, &from[at + 2], 2);
        else if (side == 0) { over = true; break; }
        be.push_back((s16)__builtin_bswap16((u16)r));
        be.push_back((s16)__builtin_bswap16((u16)l));
      }
      if (over) break;
      if (side) mixer.PushStreamingSamples(be.data(), be.size() / 2); else mixer.PushSamples(be.data(), be.size() / 2);
    }
    if (over) break;
    const u64 speed = speeds[out.size() / 2 / 48000 % speeds.size()];
    for (owed += field * 100 * 48000 / speed; owed >= 512ull * 486000000; owed -= 512ull * 486000000) {
      out.resize(out.size() + 1024);
      mixer.Mix(&out[out.size() - 1024], 512);
    }
  }
  FILE* f = fopen(argv[2], "wb");
  const u32 bytes = (u32)out.size() * 2;
  const u32 head[11] = {0x46464952, bytes + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 48000, 192000, 0x00100004, 0x61746164, bytes};
  fwrite(head, 4, 11, f);
  fwrite(out.data(), 2, out.size(), f);
  fclose(f);
}
