#!/bin/zsh
# Records guest/ref/pad.txt.gz with Dolphin's own code for sticks and triggers: padref.sh DOLPHIN_SOURCE
set -e
D=$1; C=$D/Source/Core; I=$C/InputCommon; G=${0:A:h}; T=$(mktemp -d)
for f in $G/padref.cpp $I/ControllerEmu/{StickGate,ControllerEmu}.cpp $I/ControllerEmu/ControlGroup/{ControlGroup,MixedTriggers,AnalogStick}.cpp \
  $I/ControllerEmu/Control/{Control,Input,Output}.cpp $I/ControllerEmu/Setting/NumericSetting.cpp $I/ControlReference/{ControlReference,ExpressionParser,FunctionExpression}.cpp \
  $I/ControllerInterface/CoreDevice.cpp $C/Common/{IniFile,StringUtil}.cpp; do
  clang++ -std=c++23 -O1 -w -DFMT_HEADER_ONLY -D_ARCH_64=1 -D_M_ARM_64=1 -I$C -I$D/Externals/fmt/fmt/include -c $f -o $T/${f:t:r}.o
done
clang++ $T/*.o -o $T/padref -framework CoreFoundation -liconv
python3 $G/padcases.py | $T/padref | gzip -9n > $G/ref/pad.txt.gz
