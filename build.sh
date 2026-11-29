#!/usr/bin/env bash
set -e

MODE="x86_64_uefi"
COMPILER=""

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
    if [ "$HOST_ARCH" != "x86_64" ] && command -v clang >/dev/null 2>&1; then
        COMPILER="clang"
    else
        COMPILER="gcc"
    fi
fi

if [ "$COMPILER" != "gcc" ] && [ "$COMPILER" != "clang" ]; then
    echo "[ERROR] Unsupported compiler '$COMPILER'. Use --compiler=gcc or --compiler=clang"
    exit 1
fi

mkdir -p build disk/efi/boot disk/sys disk/sys/icons
PYTHON_BIN="python3"
command -v python3 >/dev/null 2>&1 || PYTHON_BIN="python"

if command -v rsvg-convert >/dev/null 2>&1 && [ -x tools/sonion_img/sonion_img ]; then
    for pair in "COMPUTER:monitor" "FILES:folder" "SETTINGS:settings"; do
        name="${pair%%:*}"; source="${pair##*:}"
        rsvg-convert -w 64 -h 64 "assets/icons/$source.svg" -o "build/$name.png"
        tools/sonion_img/sonion_img "build/$name.png" -o "disk/sys/icons/$name.bin"
    done
fi
[ -f assets/WALLPAPER.BIN ] && cp -f assets/WALLPAPER.BIN disk/sys/wallpaper.bin

CMAKE_BIN=""
if command -v cmake >/dev/null 2>&1; then CMAKE_BIN="cmake"; elif [ -x "/c/Program Files/CMake/bin/cmake.exe" ]; then CMAKE_BIN="/c/Program Files/CMake/bin/cmake.exe"; fi

if [ -n "$CMAKE_BIN" ]; then
    PREV_COMP=""
    [ -f build-cmake/.compiler ] && PREV_COMP="$(cat build-cmake/.compiler)"
    if [ "$PREV_COMP" != "$COMPILER" ]; then
        rm -rf build-cmake && mkdir -p build-cmake && echo "$COMPILER" > build-cmake/.compiler
    fi
    if [ ! -f build-cmake/CMakeCache.txt ]; then
        if command -v ninja >/dev/null 2>&1; then "$CMAKE_BIN" -S . -B build-cmake -G Ninja -DSONION_COMPILER="$COMPILER"
        elif command -v mingw32-make >/dev/null 2>&1; then "$CMAKE_BIN" -S . -B build-cmake -G "MinGW Makefiles" -DSONION_COMPILER="$COMPILER"
        else "$CMAKE_BIN" -S . -B build-cmake -G "Unix Makefiles" -DSONION_COMPILER="$COMPILER"; fi
    fi
    case "$MODE" in
        iso) "$CMAKE_BIN" --build build-cmake --target sonionos_all && "$PYTHON_BIN" scripts/make_iso.py && exit 0 ;;
        x86_64_bios) "$CMAKE_BIN" --build build-cmake --target x86_64_bios ;;
        x86_64_uefi) "$CMAKE_BIN" --build build-cmake --target x86_64_uefi ;;
        *) echo "Usage: ./build.sh [x86_64_uefi | x86_64_bios | iso] [--compiler=gcc | --compiler=clang]"; exit 1 ;;
    esac
else
    if [ "$COMPILER" = "clang" ]; then
        CC_CMD=(clang --target=x86_64-w64-windows-gnu); LD_FLAG=(-fuse-ld=lld); BIOS_LD=(ld.lld -mi386pep)
        OBJCOPY_BIN="llvm-objcopy"; command -v llvm-objcopy >/dev/null 2>&1 || OBJCOPY_BIN="objcopy"
    else
        if command -v x86_64-w64-mingw32-gcc >/dev/null 2>&1; then
            CC_CMD=(x86_64-w64-mingw32-gcc); BIOS_LD=(x86_64-w64-mingw32-ld); OBJCOPY_BIN="x86_64-w64-mingw32-objcopy"
        else
            CC_CMD=(gcc -m64); BIOS_LD=(ld); OBJCOPY_BIN="objcopy"
        fi
        LD_FLAG=()
    fi

    UFLAGS=(-O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser -Ikernel/include -Ilib/include -Ikernel/include/libc)
    USRCS=(user/init.c user/ulibc/stdio.c user/ulibc/time.c user/ulibc/memory.c kernel/libc/string.c kernel/libc/stdlib.c kernel/libc/math.c kernel/libc/setjmp.c kernel/libc/locale_signal.c)
    "${CC_CMD[@]}" "${UFLAGS[@]}" "${USRCS[@]}" "${LD_FLAG[@]}" -nostdlib -Wl,--disable-dynamicbase,--image-base,0x0,-T,user/user.ld -o build/init.elf
    "$OBJCOPY_BIN" -O binary build/init.elf disk/sys/init.bin

    if [ -f "user/ui/main.c" ]; then
        ZSH_LIBS=()
        if [ -f "sdk/lib/libzsh.a" ] && [ -f "build/zsh/src/Src/zsh_main.o" ]; then ZSH_LIBS=(build/zsh/src/Src/zsh_main.o sdk/lib/libzsh.a sdk/lib/termcap.o); fi
        "${CC_CMD[@]}" -O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser/ui -Iuser/apps/terminal -Isdk/include user/ui/*.c user/ui/drivers/*.c user/apps/terminal/*.c sdk/lib/crt0.o sdk/lib/img.o sdk/lib/stdio.o sdk/lib/time.o sdk/lib/memory.o kernel/libc/string.c kernel/libc/stdlib.c kernel/libc/math.c sdk/lib/setjmp.o sdk/lib/locale_signal.o "${ZSH_LIBS[@]}" "${LD_FLAG[@]}" -nostdlib -Wl,--disable-dynamicbase,--image-base,0x0,-T,sdk/lib/child.ld -o build/desktop.elf
        "$OBJCOPY_BIN" -O binary build/desktop.elf disk/sys/desktop.son
    fi

    KSRCS=(kernel/arch/gdt.c kernel/arch/paging.c kernel/arch/syscall.c kernel/arch/vmm.c kernel/drivers/acpi.c kernel/drivers/battery.c kernel/drivers/ahci.c kernel/drivers/ata.c kernel/drivers/blockdev.c kernel/drivers/nvme.c kernel/drivers/pci.c kernel/drivers/audio.c kernel/drivers/usb_msc.c kernel/fs/fat32.c kernel/libc/memory.c lib/img/img.c kernel/libc/setjmp.c kernel/libc/string.c kernel/libc/time.c kernel/console.c kernel/splash.c kernel/kernel.c kernel/sched.c kernel/kbd_events.c kernel/panic.c)
    "$PYTHON_BIN" scripts/embed_logo.py

    build_uefi() {
        "${CC_CMD[@]}" -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -mno-red-zone "${LD_FLAG[@]}" -nostdlib -Wl,--subsystem,10 -e efi_main -DSONION_KERNEL -Ikernel/include -Ilib/include -Ikernel/include/libc boot/uefi/main.c "${KSRCS[@]}" -o disk/efi/boot/bootx64.efi
        "$PYTHON_BIN" scripts/sign_efi.py
    }
    build_bios() {
        nasm -f bin boot/bios/boot.asm -o build/bios_boot.bin
        nasm -f win64 boot/bios/entry64.asm -o build/entry64.o
        OBJS=(build/entry64.o)
        for src in boot/bios/bios_hal.c "${KSRCS[@]}"; do
            obj="build/$(basename "$src" .c).o"
            "${CC_CMD[@]}" -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone -mno-avx -fno-tree-loop-distribute-patterns -DSONION_KERNEL -Ikernel/include -Ilib/include -Ikernel/include/libc -c "$src" -o "$obj"
            OBJS+=("$obj")
        done
        "${BIOS_LD[@]}" --disable-dynamicbase --image-base 0x10000 -T boot/bios/bios.ld -o build/bios_kernel.elf "${OBJS[@]}"
        "$PYTHON_BIN" scripts/build_flat.py
    }

    case "$MODE" in
        x86_64_uefi) build_uefi ;;
        x86_64_bios) build_bios ;;
        iso) build_uefi; build_bios; "$PYTHON_BIN" scripts/make_iso.py; exit 0 ;;
        *) echo "Usage: ./build.sh [x86_64_uefi | x86_64_bios | iso] [--compiler=gcc | --compiler=clang]"; exit 1 ;;
    esac
fi

QEMU="${QEMU:-}"
if [ -z "$QEMU" ]; then
    if command -v qemu-system-x86_64 >/dev/null 2>&1; then QEMU="qemu-system-x86_64"; elif [ -x "/c/Program Files/qemu/qemu-system-x86_64.exe" ]; then QEMU="/c/Program Files/qemu/qemu-system-x86_64.exe"; fi
fi
OVMF_FD="${OVMF_FD:-}"
if [ -z "$OVMF_FD" ]; then
    for candidate in /usr/share/OVMF/OVMF_CODE.fd /usr/share/edk2/ovmf/OVMF_CODE.fd /usr/share/qemu/edk2-x86_64-code.fd /data/data/com.termux/files/usr/share/qemu/edk2-x86_64-code.fd "/c/Program Files/qemu/share/edk2-x86_64-code.fd"; do
        [ -f "$candidate" ] && OVMF_FD="$candidate" && break
    done
fi

[ "$NO_RUN" = "1" ] && echo "[OK] Build finished (--no-run)." && exit 0

if [ "$MODE" = "x86_64_bios" ]; then
    "$QEMU" -cpu max -m 512M -device AC97 -drive file=build/sonionos_bios.img,format=raw,if=ide,index=0 -drive file=fat:rw:disk,format=raw,if=ide,index=1 -display sdl,grab-mod=lctrl-lalt -serial none
else
    [ -z "$OVMF_FD" ] && echo "[ERROR] OVMF firmware not found!" && exit 1
    "$QEMU" -cpu max -m 512M -device AC97 -drive if=pflash,format=raw,readonly=on,file="$OVMF_FD" -drive file=fat:rw:disk,format=raw -display sdl,grab-mod=lctrl-lalt -serial none
fi