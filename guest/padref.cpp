// Prints what Dolphin's own code makes of sticks and triggers, for `guest/ref/pad.txt.gz`: built by padref.sh with
// Dolphin's sources, not copies of them. Reads cases as `gekko --try-pads` does and adds the answers.
#include <cstdio>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include "Common/CommonFuncs.h"
#include "Common/FileUtil.h"
#include "Common/IniFile.h"
#include "Common/Logging/Log.h"
#include "Common/MsgHandler.h"
#include "Core/HW/GCPadEmu.h"
#include "InputCommon/ControllerEmu/ControlGroup/AnalogStick.h"
#include "InputCommon/ControllerEmu/ControlGroup/Buttons.h"
#include "InputCommon/ControllerEmu/ControlGroup/MixedTriggers.h"
#include "InputCommon/ControllerEmu/ControllerEmu.h"
#include "InputCommon/ControllerInterface/CoreDevice.h"

// What those sources want from the rest of Dolphin and don't use here.
bool File::RenameSync(const std::string&, const std::string&) { return false; }
std::string File::GetTempFilenameForAtomicWrite(std::string s) { return s; }
std::string Common::GetStringT(const char* s) { return s; }
std::string Common::LastStrerrorString() { return ""; }
void Common::Log::GenericLogFmtImpl(LogLevel, LogType, const char*, int, fmt::string_view, const fmt::format_args&) {}

using namespace ControllerEmu;
int main() {
  ControlReference::SetInputGate(true);
  std::string line;
  while (std::getline(std::cin, line)) {
    Common::IniFile::Section s("P");
    size_t at = 0;
    while (at < line.size()) {
      size_t end = std::min(line.find(';', at), line.size()), eq = line.find('=', at);
      s.Set(line.substr(at, eq - at), line.substr(eq + 1, end - eq - 1));
      at = end + 1;
    }
    OctagonAnalogStick main("Main Stick", "", 0.7937125), c("C-Stick", "", 0.7221375);
    MixedTriggers t("Triggers");
    for (const char* n : {"L", "R", "L-Analog", "R-Analog"}) t.AddInput(Translatability::Translate, n);
    ciface::Core::DeviceContainer none;
    ciface::ExpressionParser::ControlEnvironment::VariableContainer vars;
    ciface::ExpressionParser::ControlEnvironment env(none, {}, vars);
    for (ControlGroup* g : {(ControlGroup*)&main, (ControlGroup*)&c, (ControlGroup*)&t}) g->LoadConfig(&s, ""), g->UpdateReferences(env);
    const auto m = main.GetState(), q = c.GetState();
    u16 bits = 0;
    static const u16 masks[] = {0x40, 0x20};
    double pull[2];
    t.GetState(&bits, masks, pull);
    auto stick = [](double v) { return unsigned(MapFloat<u8>(v, 0x80, 1)); };
    printf("%s -> %02x %02x%02x %02x%02x %02x%02x\n", line.c_str(), bits, stick(m.x), stick(m.y), stick(q.x), stick(q.y),
           unsigned(MapFloat<u8>(pull[0], 0)), unsigned(MapFloat<u8>(pull[1], 0)));
  }
}
