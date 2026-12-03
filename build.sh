#!/usr/bin/env bash
set -e
python3 scripts/sync_assets.py 2>/dev/null || python scripts/sync_assets.py

MODE="x86_64_uefi"
COMPILER=""
NO_RUN=0
for arg in "$@"; do
    case "$arg" in
        --compiler=clang) COMPILER="clang" ;;
        --compiler=gcc)   COMPILER="gcc" ;;
        --compiler=*)     COMPILER="${arg#--compiler=}" ;;
        --no-run)         NO_RUN=1 ;;
        *)                MODE="$arg" ;;
    esac
done

if [ -z "$COMPILER" ]; then
    HOST_ARCH="$(uname -m 2>/dev/null || echo unknown)"
    if [ "$HOST_ARCH" != "x86_64" ] && command -v clang >/dev/null 2>&1; then COMPILER="clang"; else COMPILER="gcc"; fi
fi
if [ "$COMPILER" != "gcc" ] && [ "$COMPILER" != "clang" ]; then echo "[ERROR] Use --compiler=gcc or --compiler=clang"; exit 1; fi

mkdir -p build disk/efi/boot disk/system disk/system/icons disk/system/fonts
PYTHON_BIN="python3"; command -v python3 >/dev/null 2>&1 || PYTHON_BIN="python"
CMAKE_BIN=""; command -v cmake >/dev/null 2>&1 && CMAKE_BIN="cmake"; [ -z "$CMAKE_BIN" ] && [ -x "/c/Program Files/CMake/bin/cmake.exe" ] && CMAKE_BIN="/c/Program Files/CMake/bin/cmake.exe"

if [ -n "$CMAKE_BIN" ]; then
    PREV_COMP=""; [ -f build-cmake/.compiler ] && PREV_COMP="$(cat build-cmake/.compiler)"
    [ "$PREV_COMP" != "$COMPILER" ] && rm -rf build-cmake && mkdir -p build-cmake && echo "$COMPILER" > build-cmake/.compiler
    if [ ! -f build-cmake/CMakeCache.txt ]; then
        if command -v ninja >/dev/null 2>&1; then "$CMAKE_BIN" -S . -B build-cmake -G Ninja -DSONION_COMPILER="$COMPILER"
        elif command -v mingw32-make >/dev/null 2>&1; then "$CMAKE_BIN" -S . -B build-cmake -G "MinGW Makefiles" -DSONION_COMPILER="$COMPILER"
        else "$CMAKE_BIN" -S . -B build-cmake -G "Unix Makefiles" -DSONION_COMPILER="$COMPILER"; fi
    fi
    case "$MODE" in
        iso) "$CMAKE_BIN" --build build-cmake --target sonionos_all && "$PYTHON_BIN" scripts/make_iso.py && echo "[READY] Built build/sonionOS.iso!" && exit 0 ;;
        x86_64_bios) "$CMAKE_EXE" --build build-cmake --target x86_64_bios 2>/dev/null || "$CMAKE_BIN" --build build-cmake --target x86_64_bios ;;
        x86_64_uefi) "$CMAKE_BIN" --build build-cmake --target x86_64_uefi ;;
        *) echo "Usage: ./build.sh [x86_64_uefi | x86_64_bios | iso] [--compiler=gcc | --compiler=clang] [--no-run]"; exit 1 ;;
    esac
else
    if [ "$COMPILER" = "clang" ]; then CC_CMD=(clang --target=x86_64-w64-windows-gnu); LD_FLAG=(-fuse-ld=lld); BIOS_LD=(ld.lld -mi386pep); OBJCOPY_BIN="llvm-objcopy"
    elif command -v x86_64-w64-mingw32-gcc >/dev/null 2>&1; then CC_CMD=(x86_64-w64-mingw32-gcc); LD_FLAG=(); BIOS_LD=(x86_64-w64-mingw32-ld); OBJCOPY_BIN="x86_64-w64-mingw32-objcopy"
    else CC_CMD=(gcc -m64); LD_FLAG=(); BIOS_LD=(ld); OBJCOPY_BIN="objcopy"; fi

    UFLAGS=(-O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser -Ikernel/include -Ilib/include -Ikernel/include/libc)
    "${CC_CMD[@]}" "${UFLAGS[@]}" user/init.c user/ulibc/stdio.c user/ulibc/time.c user/ulibc/memory.c kernel/libc/string.c kernel/libc/stdlib.c kernel/libc/math.c kernel/libc/setjmp.c kernel/libc/locale_signal.c "${LD_FLAG[@]}" -nostdlib -Wl,--disable-dynamicbase,--image-base,0x0,-T,user/user.ld -o build/init.elf
    "$OBJCOPY_BIN" -O binary build/init.elf disk/system/init.bin
    ZSH_LIBS=(); [ -f "sdk/lib/libzsh.a" ] && [ -f "build/zsh/src/Src/zsh_main.o" ] && ZSH_LIBS=(build/zsh/src/Src/zsh_main.o sdk/lib/libzsh.a sdk/lib/termcap.o)
    FT_SRCS=(third_party/freetype/src/base/ftbase.c third_party/freetype/src/base/ftinit.c third_party/freetype/src/base/ftsystem.c third_party/freetype/src/base/ftdebug.c third_party/freetype/src/base/ftglyph.c third_party/freetype/src/base/ftbitmap.c third_party/freetype/src/base/ftstroke.c third_party/freetype/src/base/ftbbox.c third_party/freetype/src/base/ftmm.c third_party/freetype/src/truetype/truetype.c third_party/freetype/src/cff/cff.c third_party/freetype/src/sfnt/sfnt.c third_party/freetype/src/smooth/smooth.c third_party/freetype/src/psaux/psaux.c third_party/freetype/src/psnames/psnames.c third_party/freetype/src/pshinter/pshinter.c third_party/freetype/src/autofit/autofit.c)
    "${CC_CMD[@]}" -O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -mno-avx -fno-tree-vectorize -mstackrealign -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -DFT2_BUILD_LIBRARY "-DFT_CONFIG_MODULES_H=<ftmodule.h>" "-DFT_CONFIG_OPTIONS_H=<ftoption.h>" -Iuser/ui -Ithird_party/freetype_cfg -Ithird_party/freetype/include -Iuser/apps/terminal -Isdk/include -Ikernel/include/libc user/ui/*.c user/ui/drivers/*.c user/apps/terminal/*.c lib/img/*.c user/ulibc/memory.c "${FT_SRCS[@]}" sdk/lib/crt0.o sdk/lib/stdio.o sdk/lib/time.o kernel/libc/string.c kernel/libc/stdlib.c kernel/libc/math.c sdk/lib/setjmp.o sdk/lib/locale_signal.o "${ZSH_LIBS[@]}" "${LD_FLAG[@]}" -nostdlib -Wl,--disable-dynamicbase,--image-base,0x0,-T,sdk/lib/child.ld -o build/desktop.elf
    "$OBJCOPY_BIN" -O binary build/desktop.elf disk/system/desktop.son
    KSRCS=(kernel/arch/gdt.c kernel/arch/paging.c kernel/arch/syscall.c kernel/arch/vmm.c kernel/drivers/acpi.c kernel/drivers/battery.c kernel/drivers/ahci.c kernel/drivers/ata.c kernel/drivers/blockdev.c kernel/drivers/nvme.c kernel/drivers/pci.c kernel/drivers/audio.c kernel/drivers/usb_msc.c kernel/fs/fat32.c kernel/libc/memory.c lib/img/*.c kernel/libc/setjmp.c kernel/libc/string.c kernel/libc/time.c kernel/console.c kernel/splash.c kernel/kernel.c kernel/sched.c kernel/kbd_events.c kernel/panic.c)
    "$PYTHON_BIN" scripts/embed_logo.py
    build_uefi() { "${CC_CMD[@]}" -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -mno-red-zone "${LD_FLAG[@]}" -nostdlib -Wl,--subsystem,10 -e efi_main -DSONION_KERNEL -Ikernel/include -Ilib/include -Ikernel/include/libc boot/uefi/main.c "${KSRCS[@]}" -o disk/efi/boot/bootx64.efi && "$PYTHON_BIN" scripts/sign_efi.py; }
    build_bios() { nasm -f bin boot/bios/boot.asm -o build/bios_boot.bin && nasm -f win64 boot/bios/entry64.asm -o build/entry64.o && OBJS=(build/entry64.o); for src in boot/bios/bios_hal.c "${KSRCS[@]}"; do obj="build/$(basename "$src" .c).o"; "${CC_CMD[@]}" -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone -mno-avx -fno-tree-loop-distribute-patterns -DSONION_KERNEL -Ikernel/include -Ilib/include -Ikernel/include/libc -c "$src" -o "$obj"; OBJS+=("$obj"); done; "${BIOS_LD[@]}" --disable-dynamicbase --image-base 0x10000 -T boot/bios/bios.ld -o build/bios_kernel.elf "${OBJS[@]}" && "$PYTHON_BIN" scripts/build_flat.py; }
    case "$MODE" in
        x86_64_uefi) build_uefi ;;
        x86_64_bios) build_bios ;;
        iso) build_uefi; build_bios; "$PYTHON_BIN" scripts/make_iso.py; echo "[READY] Built build/sonionOS.iso!"; exit 0 ;;
        *) echo "Usage: ./build.sh [x86_64_uefi | x86_64_bios | iso] [--compiler=gcc | --compiler=clang] [--no-run]"; exit 1 ;;
    esac
fi

[ "$NO_RUN" = "1" ] && echo "[OK] Build finished (--no-run)." && exit 0
QEMU="${QEMU:-}"; [ -z "$QEMU" ] && { command -v qemu-system-x86_64 >/dev/null 2>&1 && QEMU="qemu-system-x86_64" || QEMU="/c/Program Files/qemu/qemu-system-x86_64.exe"; }
OVMF_FD="${OVMF_FD:-}"; if [ -z "$OVMF_FD" ]; then for c in /usr/share/OVMF/OVMF_CODE.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/qemu/edk2-x86_64-code.fd /data/data/com.termux/files/usr/share/qemu/edk2-x86_64-code.fd "/c/Program Files/qemu/share/edk2-x86_64-code.fd"; do [ -f "$c" ] && OVMF_FD="$c" && break; done; fi
HOST_TZ="$(python3 -c "import time; off=-time.altzone if time.daylight else -time.timezone; print(f'TZ={off:+d}:{time.tzname[0]}')" 2>/dev/null || echo TZ=+19800:IST)"
ACCEL_ARGS=(-accel kvm -accel whpx,kernel-irqchip=off -accel tcg,thread=multi)
if [ "$MODE" = "x86_64_bios" ]; then "$QEMU" "${ACCEL_ARGS[@]}" -cpu max -m 512M -device AC97 -nic user,model=rtl8139 -acpitable file=build/battery.aml -smbios "type=11,value=$HOST_TZ" -drive file=build/sonionos_bios.img,format=raw,if=ide,index=0 -drive file=fat:rw:disk,format=raw,if=ide,index=1 -display sdl,grab-mod=lctrl-lalt -serial none
else [ -z "$OVMF_FD" ] && echo "[ERROR] OVMF firmware not found!" && exit 1; "$QEMU" "${ACCEL_ARGS[@]}" -cpu max -m 512M -device AC97 -nic user,model=rtl8139 -acpitable file=build/battery.aml -smbios "type=11,value=$HOST_TZ" -drive if=pflash,format=raw,readonly=on,file="$OVMF_FD" -drive file=fat:rw:disk,format=raw -display sdl,grab-mod=lctrl-lalt -serial none; fi