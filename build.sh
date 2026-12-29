#!/bin/sh
# Usage: ./build.sh [build-number] [owner/repo]
set -e
B=${1:-0}; R=${2:-}
rm -rf out; mkdir -p out/mh out/core out/ui
CC=x86_64-w64-mingw32-gcc; CXX="x86_64-w64-mingw32-g++ -std=c++17 -O2 -D_WIN32_WINNT=0x0A00 -DNOMINMAX -DNDEBUG"
M=third_party/minhook; I=third_party/imgui
for f in $M/src/*.c $M/src/hde/hde64.c; do $CC -O2 -I$M/include -c $f -o out/mh/$(basename $f .c).o; done
UIF="$I/imgui.cpp $I/imgui_draw.cpp $I/imgui_tables.cpp $I/imgui_widgets.cpp"
# the game DLL: features plus the in-game menu (Direct3D 12)
for f in src/core.cpp src/ui.cpp src/game/*.cpp $UIF $I/backends/imgui_impl_win32.cpp $I/backends/imgui_impl_dx12.cpp; do
  $CXX -I$M/include -I$I -I$I/backends -Isrc -Isrc/game -c $f -o out/core/$(basename $f .cpp).o; done
x86_64-w64-mingw32-windres --include-dir third_party/inter --include-dir src src/fonts.rc out/fonts.o
$CXX -shared -static -s out/fonts.o out/core/*.o out/mh/*.o -o out/dtspeed.dll -ld3dcompiler -ldxgi -ldxguid -ldwmapi -limm32 -lgdi32 -luuid
x86_64-w64-mingw32-windres --include-dir out --include-dir third_party/inter --include-dir src src/res.rc out/res.o
# the trainer program: injects, updates, and shows the same menu if the game one is unavailable (Direct3D 11)
for f in src/trainer.cpp src/ui.cpp $UIF $I/backends/imgui_impl_win32.cpp $I/backends/imgui_impl_dx11.cpp; do
  $CXX -municode -DBUILD=$B "-DREPO=\"$R\"" -I$I -Isrc -c $f -o out/ui/$(basename $f .cpp).o; done
$CXX -static -s -municode -mwindows out/ui/*.o out/res.o \
  -o out/DirtTownTrainer.exe -lwinhttp -lbcrypt -ld3d11 -ld3dcompiler -ldxgi -ldwmapi -limm32 -lgdi32 -lshell32
echo $B > out/version.txt
(cd out && sha256sum DirtTownTrainer.exe > DirtTownTrainer.exe.sha256)
