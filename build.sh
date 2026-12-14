#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

x86_64-w64-mingw32-windres res/app.rc -O coff -o app.res
x86_64-w64-mingw32-gcc -O2 -Os -s -Wall -Wextra -municode -DUNICODE -D_UNICODE \
  src/main.c app.res -o capstray-x64.exe \
  -mwindows -luser32 -lshell32 -lgdi32 -ladvapi32

echo "Built: capstray-x64.exe"
