#!/usr/bin/env bash
set -e

MODE="${1:-x86_64_uefi}"
mkdir -p build disk/EFI/BOOT disk/USER disk/SYSTEM/ICONS

PYTHON_BIN="python3"
command -v python3 >/dev/null 2>&1 || PYTHON_BIN="python"

if command -v rsvg-convert >/dev/null 2>&1 && [ -x tools/sonion_img/sonion_img ]; then
    for pair in "COMPUTER:monitor" "FILES:folder" "SETTINGS:settings"; do
        name="${pair%%:*}"
        source="${pair##*:}"
        rsvg-convert -w 64 -h 64 "assets/icons/$source.svg" -o "build/$name.png"
        tools/sonion_img/sonion_img "build/$name.png" -o "disk/SYSTEM/ICONS/$name.BIN"
    done
fi
[ -f assets/WALLPAPER.BIN ] && cp -f assets/WALLPAPER.BIN disk/SYSTEM/WALLPAPER.BIN

QEMU="${QEMU:-}"
if [ -z "$QEMU" ]; then
    if command -v qemu-system-x86_64 >/dev/null 2>&1; then
        QEMU="qemu-system-x86_64"
    elif [ -x "/c/Program Files/qemu/qemu-system-x86_64.exe" ]; then
        QEMU="/c/Program Files/qemu/qemu-system-x86_64.exe"
    else
        QEMU="qemu-system-x86_64"
    fi
fi

OVMF_FD="${OVMF_FD:-}"
if [ -z "$OVMF_FD" ]; then
    for candidate in \
        /usr/share/OVMF/OVMF_CODE.fd \
        /usr/share/edk2/ovmf/OVMF_CODE.fd \
        /usr/share/qemu/edk2-x86_64-code.fd \
        "/c/Program Files/qemu/share/edk2-x86_64-code.fd"
    do
        [ -f "$candidate" ] && OVMF_FD="$candidate" && break
    done
fi

CMAKE_BIN=""
if command -v cmake >/dev/null 2>&1; then
    CMAKE_BIN="cmake"
elif [ -x "/c/Program Files/CMake/bin/cmake.exe" ]; then
    CMAKE_BIN="/c/Program Files/CMake/bin/cmake.exe"
fi

if [ -n "$CMAKE_BIN" ]; then
    if [ ! -f build-cmake/CMakeCache.txt ]; then
        if command -v ninja >/dev/null 2>&1; then
            "$CMAKE_BIN" -S . -B build-cmake -G Ninja
        elif command -v mingw32-make >/dev/null 2>&1; then
            "$CMAKE_BIN" -S . -B build-cmake -G "MinGW Makefiles"
        else
            "$CMAKE_BIN" -S . -B build-cmake -G "Unix Makefiles"
        fi
    fi
    case "$MODE" in
        iso)
            echo "=== [CMAKE] Building x86_64_uefi + x86_64_bios for ISO ==="
            "$CMAKE_BIN" --build build-cmake --target sonionos_all
            "$PYTHON_BIN" scripts/make_iso.py
            echo "[READY] Built build/sonionOS.iso!"
            exit 0
            ;;
        x86_64_bios)
            echo "=== [CMAKE] Building Target: x86_64_bios ==="
            "$CMAKE_BIN" --build build-cmake --target x86_64_bios
            ;;
        x86_64_uefi)
            echo "=== [CMAKE] Building Target: x86_64_uefi ==="
            "$CMAKE_BIN" --build build-cmake --target x86_64_uefi
            ;;
        *)
            echo "Usage: ./build.sh [x86_64_uefi | x86_64_bios | iso]"
            exit 1
            ;;
    esac
else
    echo "[INFO] CMake not found - building target [$MODE] directly with GCC/NASM..."
    CC="${CC:-gcc}"
    LD="${LD:-ld}"
    OBJCOPY="${OBJCOPY:-objcopy}"

    UFLAGS=(-O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser -Ikernel/include -Ilib/include -Ikernel/include/libc)
    USRCS=(user/init.c user/ulibc/stdio.c user/ulibc/time.c user/ulibc/memory.c kernel/libc/string.c kernel/libc/stdlib.c kernel/libc/math.c kernel/libc/setjmp.c kernel/libc/locale_signal.c)

    echo "=== [1/3] Compiling Ring 3 INIT.BIN ==="
    "$CC" "${UFLAGS[@]}" "${USRCS[@]}" -nostdlib -Wl,--disable-dynamicbase,--image-base,0x0,-T,user/user.ld -o build/init.elf
    "$OBJCOPY" -O binary build/init.elf disk/USER/INIT.BIN

    if [ -f "user/ui/main.c" ]; then
        echo "=== [2/3] Compiling Ring 3 DESKTOP.SON ==="
        ZSH_LIBS=()
        if [ -f "sdk/lib/libzsh.a" ] && [ -f "build/zsh/src/Src/zsh_main.o" ]; then
            ZSH_LIBS=(build/zsh/src/Src/zsh_main.o sdk/lib/libzsh.a sdk/lib/termcap.o)
        fi
        "$CC" -O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser/ui -Iuser/apps/terminal -Isdk/include user/ui/*.c user/ui/drivers/*.c user/apps/terminal/*.c sdk/lib/crt0.o sdk/lib/img.o sdk/lib/stdio.o sdk/lib/time.o sdk/lib/memory.o kernel/libc/string.c kernel/libc/stdlib.c kernel/libc/math.c sdk/lib/setjmp.o sdk/lib/locale_signal.o "${ZSH_LIBS[@]}" -nostdlib -Wl,--disable-dynamicbase,--image-base,0x0,-T,sdk/lib/child.ld -o build/desktop.elf
        "$OBJCOPY" -O binary build/desktop.elf disk/USER/DESKTOP.SON
    fi

    KSRCS=(kernel/arch/gdt.c kernel/arch/paging.c kernel/arch/syscall.c kernel/arch/vmm.c kernel/drivers/acpi.c kernel/drivers/battery.c kernel/drivers/ahci.c kernel/drivers/ata.c kernel/drivers/blockdev.c kernel/drivers/nvme.c kernel/drivers/pci.c kernel/drivers/audio.c kernel/drivers/usb_msc.c kernel/fs/fat32.c kernel/libc/memory.c lib/img/img.c kernel/libc/setjmp.c kernel/libc/string.c kernel/libc/time.c kernel/console.c kernel/splash.c kernel/kernel.c kernel/sched.c kernel/kbd_events.c kernel/panic.c)
    "$PYTHON_BIN" scripts/embed_logo.py

    build_uefi() {
        echo "=== [3/3] Compiling Target: x86_64_uefi (boot/uefi/* + kernel) ==="
        "$CC" -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -mno-red-zone -nostdlib -Wl,--subsystem,10 -e efi_main -DSONION_KERNEL -Ikernel/include -Ilib/include -Ikernel/include/libc boot/uefi/main.c "${KSRCS[@]}" -o disk/EFI/BOOT/BOOTX64.EFI
        "$PYTHON_BIN" scripts/sign_efi.py
    }

    build_bios() {
        echo "=== [3/3] Compiling Target: x86_64_bios (boot/bios/* + kernel) ==="
        nasm -f bin boot/bios/boot.asm -o build/bios_boot.bin
        nasm -f win64 boot/bios/entry64.asm -o build/entry64.o
        OBJS=(build/entry64.o)
        for src in boot/bios/bios_hal.c "${KSRCS[@]}"; do
            obj="build/$(basename "$src" .c).o"
            "$CC" -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone -mno-avx -fno-tree-loop-distribute-patterns -DSONION_KERNEL -Ikernel/include -Ilib/include -Ikernel/include/libc -c "$src" -o "$obj"
            OBJS+=("$obj")
        done
        "$LD" --disable-dynamicbase --image-base 0x10000 -T boot/bios/bios.ld -o build/bios_kernel.elf "${OBJS[@]}"
        "$PYTHON_BIN" scripts/build_flat.py
        cat build/bios_boot.bin build/bios_kernel.bin > build/sonionos_bios.img
        truncate -s 8388608 build/sonionos_bios.img 2>/dev/null || "$PYTHON_BIN" -c "open('build/sonionos_bios.img','ab').truncate(8388608)"
    }

    case "$MODE" in
        x86_64_uefi) build_uefi ;;
        x86_64_bios) build_bios ;;
        iso) build_uefi; build_bios; "$PYTHON_BIN" scripts/make_iso.py; echo "[READY] Built build/sonionOS.iso!"; exit 0 ;;
        *) echo "Usage: ./build.sh [x86_64_uefi | x86_64_bios | iso]"; exit 1 ;;
    esac
fi

if [ "$MODE" = "x86_64_bios" ]; then
    echo "=== Launching QEMU (x86_64 BIOS) ==="
    "$QEMU" -cpu max -m 512M -device AC97 \
        -drive file=build/sonionos_bios.img,format=raw,if=ide,index=0 \
        -drive file=fat:rw:disk,format=raw,if=ide,index=1 \
        -display sdl,grab-mod=lctrl-lalt -serial none
else
    [ -z "$OVMF_FD" ] && echo "[ERROR] OVMF firmware not found! Set OVMF_FD to your OVMF_CODE.fd path." && exit 1
    echo "=== Launching QEMU (x86_64 UEFI) ==="
    "$QEMU" -cpu max -m 512M -device AC97 \
        -drive if=pflash,format=raw,readonly=on,file="$OVMF_FD" \
        -drive file=fat:rw:disk,format=raw \
        -display sdl,grab-mod=lctrl-lalt -serial none
fi