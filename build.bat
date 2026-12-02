@echo off
setlocal EnableDelayedExpansion
set MODE=x86_64_uefi
set COMPILER=gcc

:parse_args
if "%~1"=="" goto :args_done
set "ARG=%~1"
if /i "%ARG%"=="--compiler" (
    set "COMPILER=%~2"
    shift
) else if /i "%ARG%"=="--compiler=clang" (
    set "COMPILER=clang"
) else if /i "%ARG%"=="--compiler=gcc" (
    set "COMPILER=gcc"
) else (
    set "MODE=%ARG%"
)
shift
goto :parse_args
:args_done

if /i not "%COMPILER%"=="gcc" if /i not "%COMPILER%"=="clang" (echo [ERROR] Use --compiler=gcc or --compiler=clang && exit /b 1)
if not exist "build" mkdir "build"
if not exist "disk\efi\boot" mkdir "disk\efi\boot"
if not exist "disk\sys" mkdir "disk\sys"
if not exist "disk\sys\icons" mkdir "disk\sys\icons"

for %%N in (COMPUTER FILES SETTINGS) do (
    if exist "assets\ICONS\%%N.png" sonion_img.exe "assets\ICONS\%%N.png" -o "disk\sys\icons\%%N.bin"
    if exist "assets\ICONS\%%N.jpg" sonion_img.exe "assets\ICONS\%%N.jpg" -o "disk\sys\icons\%%N.bin"
)
if exist "assets\icons\terminal.png" copy /Y "assets\icons\terminal.png" "disk\sys\icons\terminal.png" >nul
if exist "assets\WALLPAPER.BIN" copy /Y "assets\WALLPAPER.BIN" "disk\sys\wallpaper.bin" >nul

set QEMU="C:\Program Files\qemu\qemu-system-x86_64.exe"
set OVMF_CODE="C:\Program Files\qemu\share\edk2-x86_64-code.fd"
set CMAKE_EXE=
where cmake >nul 2>nul && set CMAKE_EXE=cmake
if not defined CMAKE_EXE if exist "C:\Program Files\CMake\bin\cmake.exe" set CMAKE_EXE=C:\Program Files\CMake\bin\cmake.exe
if defined CMAKE_EXE goto :cmake_build
goto :direct_build

:cmake_build
set PREV_COMP=
if exist "build-cmake\.compiler" set /p PREV_COMP=<"build-cmake\.compiler"
if /i not "%PREV_COMP%"=="%COMPILER%" (
    if exist "build-cmake" rmdir /s /q "build-cmake"
    mkdir "build-cmake"
    echo %COMPILER%>"build-cmake\.compiler"
)
if not exist "build-cmake\CMakeCache.txt" (
    "%CMAKE_EXE%" -S . -B build-cmake -G Ninja -DSONION_COMPILER=%COMPILER%
    if errorlevel 1 (rmdir /s /q "build-cmake" 2>nul & "%CMAKE_EXE%" -S . -B build-cmake -G "MinGW Makefiles" -DSONION_COMPILER=%COMPILER%)
    if errorlevel 1 goto :error
)
if /i "%MODE%"=="iso" (
    "%CMAKE_EXE%" --build build-cmake --target sonionos_all
    if errorlevel 1 goto :error
    python scripts\make_iso.py
    if errorlevel 1 goto :error
    echo [READY] Built build\sonionOS.iso!
    exit /b 0
)
if /i "%MODE%"=="x86_64_bios" (
    "%CMAKE_EXE%" --build build-cmake --target x86_64_bios
    if errorlevel 1 goto :error
    goto :run_bios
)
if /i "%MODE%"=="x86_64_uefi" (
    "%CMAKE_EXE%" --build build-cmake --target x86_64_uefi
    if errorlevel 1 goto :error
    goto :run_uefi
)
goto :usage

:direct_build
if /i "%COMPILER%"=="clang" (set CC_CMD=clang --target=x86_64-w64-windows-gnu & set LD_LINK_FLAG=-fuse-ld=lld & set BIOS_LD=ld.lld -mi386pep & set OBJCPY=llvm-objcopy) else (set CC_CMD=gcc -m64 & set LD_LINK_FLAG= & set BIOS_LD=ld & set OBJCPY=objcopy)
if /i not "%MODE%"=="x86_64_uefi" if /i not "%MODE%"=="x86_64_bios" if /i not "%MODE%"=="iso" goto :usage
set UFLAGS=-O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser -Ikernel\include -Ilib\include -Ikernel\include\libc
set USRCS=user\init.c user\ulibc\stdio.c user\ulibc\time.c user\ulibc\memory.c kernel\libc\string.c kernel\libc\stdlib.c kernel\libc\math.c kernel\libc\setjmp.c kernel\libc\locale_signal.c
%CC_CMD% %UFLAGS% %USRCS% %LD_LINK_FLAG% -nostdlib "-Wl,--disable-dynamicbase,--image-base,0x0,-T,user\user.ld" -o build\init.elf || goto :error
%OBJCPY% -O binary build\init.elf disk\sys\init.bin || goto :error
if exist "user\ui\main.c" (
    set ZSH_LIBS=
    if exist "sdk\lib\libzsh.a" if exist "build\zsh\src\Src\zsh_main.o" set ZSH_LIBS=build\zsh\src\Src\zsh_main.o sdk\lib\libzsh.a sdk\lib\termcap.o
    %CC_CMD% -O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser\ui -Iuser\apps\terminal -Isdk\include user\ui\*.c user\ui\drivers\*.c user\apps\terminal\*.c sdk\lib\crt0.o sdk\lib\img.o sdk\lib\stdio.o sdk\lib\time.o sdk\lib\memory.o kernel\libc\string.c kernel\libc\stdlib.c kernel\libc\math.c sdk\lib\setjmp.o sdk\lib\locale_signal.o !ZSH_LIBS! %LD_LINK_FLAG% -nostdlib "-Wl,--disable-dynamicbase,--image-base,0x0,-T,sdk\lib\child.ld" -o build\desktop.elf || goto :error
    %OBJCPY% -O binary build\desktop.elf disk\sys\desktop.son || goto :error
)
set KSRCS=kernel\arch\gdt.c kernel\arch\paging.c kernel\arch\syscall.c kernel\arch\vmm.c kernel\drivers\acpi.c kernel\drivers\battery.c kernel\drivers\ahci.c kernel\drivers\ata.c kernel\drivers\blockdev.c kernel\drivers\nvme.c kernel\drivers\pci.c kernel\drivers\audio.c kernel\drivers\usb_msc.c kernel\fs\fat32.c kernel\libc\memory.c lib\img\img.c kernel\libc\setjmp.c kernel\libc\string.c kernel\libc\time.c kernel\console.c kernel\splash.c kernel\kernel.c kernel\sched.c kernel\kbd_events.c kernel\panic.c
python scripts\embed_logo.py || goto :error
if /i "%MODE%"=="x86_64_uefi" call :build_uefi || goto :error
if /i "%MODE%"=="x86_64_uefi" goto :run_uefi
if /i "%MODE%"=="x86_64_bios" call :build_bios || goto :error
if /i "%MODE%"=="x86_64_bios" goto :run_bios
if /i "%MODE%"=="iso" (call :build_uefi || goto :error && call :build_bios || goto :error && python scripts\make_iso.py || goto :error && echo [READY] Built build\sonionOS.iso! && exit /b 0)
goto :usage

:build_uefi
%CC_CMD% -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -mno-red-zone %LD_LINK_FLAG% -nostdlib "-Wl,--subsystem,10" -e efi_main -DSONION_KERNEL -Ikernel\include -Ilib\include -Ikernel\include\libc boot\uefi\main.c %KSRCS% -o disk\efi\boot\BOOTX64.EFI || exit /b 1
python scripts\sign_efi.py || exit /b 1
exit /b 0

:build_bios
where nasm >nul 2>nul || (echo [ERROR] NASM not found! && exit /b 1)
nasm -f bin boot\bios\boot.asm -o build\bios_boot.bin || exit /b 1
nasm -f win64 boot\bios\entry64.asm -o build\entry64.o || exit /b 1
for %%f in (boot\bios\bios_hal.c %KSRCS%) do (%CC_CMD% -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone -mno-avx -fno-tree-loop-distribute-patterns -DSONION_KERNEL -Ikernel\include -Ilib\include -Ikernel\include\libc -c %%f -o build\%%~nf.o || exit /b 1)
%BIOS_LD% --disable-dynamicbase --image-base 0x10000 -T boot\bios\bios.ld -o build\bios_kernel.elf build\entry64.o build\bios_hal.o build\acpi.o build\battery.o build\gdt.o build\paging.o build\syscall.o build\vmm.o build\ahci.o build\ata.o build\blockdev.o build\nvme.o build\pci.o build\audio.o build\usb_msc.o build\fat32.o build\memory.o build\img.o build\setjmp.o build\string.o build\time.o build\console.o build\splash.o build\kernel.o build\sched.o build\kbd_events.o build\panic.o || exit /b 1
python scripts\build_flat.py || exit /b 1
exit /b 0
:run_uefi
%QEMU% -cpu max -m 512M -device AC97 -drive if=pflash,format=raw,readonly=on,file=%OVMF_CODE% -drive file=fat:rw:disk,format=raw -display sdl,grab-mod=lctrl-lalt -serial none
exit /b 0
:run_bios
%QEMU% -cpu max -m 512M -device AC97 -drive file=build\sonionos_bios.img,format=raw,if=ide,index=0 -drive file=fat:rw:disk,format=raw,if=ide,index=1 -display sdl,grab-mod=lctrl-lalt -serial none
exit /b 0
:usage
echo Usage: build.bat [x86_64_uefi ^| x86_64_bios ^| iso] [--compiler=gcc ^| --compiler=clang]
exit /b 1
:error
echo [ERROR] Build failed!
exit /b 1