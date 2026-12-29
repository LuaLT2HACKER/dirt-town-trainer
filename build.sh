#!/bin/sh
# Usage: ./build.sh [build-number] [owner/repo]
set -e
B=${1:-0}; R=${2:-}
rm -rf out; mkdir -p out/mh out/core out/ui
CC=x86_64-w64-mingw32-gcc; CXX="x86_64-w64-mingw32-g++ -std=c++17 -O2 -D_WIN32_WINNT=0x0A00 -DNOMINMAX"
M=third_party/minhook; I=third_party/imgui
for f in $M/src/*.c $M/src/hde/hde64.c; do $CC -O2 -I$M/include -c $f -o out/mh/$(basename $f .c).o; done
for f in src/core.cpp src/game/*.cpp; do $CXX -I$M/include -Isrc -Isrc/game -c $f -o out/core/$(basename $f .cpp).o; done
$CXX -shared -static -s out/core/*.o out/mh/*.o -o out/dtspeed.dll
x86_64-w64-mingw32-windres --include-dir out src/res.rc out/res.o
for f in $I/imgui.cpp $I/imgui_draw.cpp $I/imgui_tables.cpp $I/imgui_widgets.cpp $I/backends/*.cpp; do
  $CXX -I$I -c $f -o out/ui/$(basename $f .cpp).o; done
$CXX -static -s -municode -mwindows -DBUILD=$B "-DREPO=\"$R\"" -Isrc -I$I src/trainer.cpp out/ui/*.o out/res.o \
  -o out/DirtTownTrainer.exe -lwinhttp -lbcrypt -ld3d11 -ld3dcompiler -ldxgi -ldwmapi -limm32 -lgdi32
echo $B > out/version.txt
(cd out && sha256sum DirtTownTrainer.exe > DirtTownTrainer.exe.sha256)
