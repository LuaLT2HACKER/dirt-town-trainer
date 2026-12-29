#!/bin/sh
# Usage: ./build.sh [build-number] [owner/repo]
set -e
B=${1:-0}; R=${2:-}
rm -rf out; mkdir -p out/obj
CC=x86_64-w64-mingw32-gcc; CXX=x86_64-w64-mingw32-g++
M=third_party/minhook
for f in $M/src/*.c $M/src/hde/hde64.c; do $CC -O2 -I$M/include -c $f -o out/obj/$(basename $f .c).o; done
$CXX -O2 -shared -static -s -I$M/include -Isrc src/speed.cpp out/obj/*.o -o out/dtspeed.dll
x86_64-w64-mingw32-windres --include-dir out src/res.rc out/res.o
$CXX -O2 -static -s -municode -mwindows -DBUILD=$B "-DREPO=\"$R\"" -Isrc src/trainer.cpp out/res.o \
  -o out/DirtTownTrainer.exe -lwinhttp -lbcrypt
echo $B > out/version.txt
(cd out && sha256sum DirtTownTrainer.exe > DirtTownTrainer.exe.sha256)
