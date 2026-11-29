#!/usr/bin/env bash
set -e

ROOT="/d/sonionos"
SDK="$ROOT/sdk"
BUILD="$ROOT/build/zsh"
mkdir -p "$BUILD"

ARC=$(ls "$ROOT"/zsh-5.9.tar* "$BUILD"/zsh-5.9.tar* 2>/dev/null | head -n 1 || true)
if [ -z "$ARC" ]; then
    echo "[ERROR] Place zsh-5.9.tar.xz inside D:\\sonionos\\ first!"
    exit 1
fi

echo "[1/3] Extracting $ARC..."
rm -rf "$BUILD/src"
mkdir -p "$BUILD/src"
tar -xf "$ARC" -C "$BUILD/src" --strip-components=1
cd "$BUILD/src"

echo "[2/3] Configuring zsh for sonionOS..."
SDK_OBJS="$SDK/lib/crt0.o $SDK/lib/stdio.o $SDK/lib/time.o $SDK/lib/memory.o $SDK/lib/string.o $SDK/lib/stdlib.o $SDK/lib/math.o $SDK/lib/setjmp.o $SDK/lib/locale_signal.o $SDK/lib/termcap.o"

./configure \
  --host=x86_64-elf \
  --disable-dynamic \
  --disable-gdbm \
  --disable-pcre \
  zsh_cv_func_tcsetpgrp=no \
  CC="gcc" \
  CFLAGS="-O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -I$SDK/include -include $SDK/include/zsh_compat.h" \
  LDFLAGS="-nostdlib -Wl,--disable-dynamicbase -Wl,--image-base,0x0 -Wl,-T,$SDK/lib/child.ld" \
  LIBS="$SDK_OBJS"

echo "[3/3] Compiling ZSH.SON..."
make -j4
BIN="Src/zsh"
[ -f "Src/zsh.exe" ] && BIN="Src/zsh.exe"
objcopy -O binary "$BIN" "$ROOT/disk/USER/ZSH.SON"
echo "[DONE] Built $ROOT/disk/USER/ZSH.SON"
