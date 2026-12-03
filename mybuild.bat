@echo off
python scripts\sync_assets.py
setlocal EnableDelayedExpansion
set MODE=x86_64_uefi
set COMPILER=gcc
set NO_RUN=0

:parse_args
if "%~1"=="" goto :args_done
set "ARG=%~1"
if /i "%ARG%"=="--compiler" (set "COMPILER=%~2" & shift) else if /i "%ARG%"=="--compiler=clang" (set "COMPILER=clang") else if /i "%ARG%"=="--compiler=gcc" (set "COMPILER=gcc") else if /i "%ARG%"=="--no-run" (set NO_RUN=1) else (set "MODE=%ARG%")
shift
goto :parse_args
:args_done

if /i not "%COMPILER%"=="gcc" if /i not "%COMPILER%"=="clang" (echo [ERROR] Use --compiler=gcc or --compiler=clang && exit /b 1)
if not exist "build" mkdir "build"
if not exist "disk\efi\boot" mkdir "disk\efi\boot"
if not exist "disk\system" mkdir "disk\system"
if not exist "disk\system\icons" mkdir "disk\system\icons"
if not exist "disk\system\fonts" mkdir "disk\system\fonts"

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
if /i not "%PREV_COMP%"=="%COMPILER%" (if exist "build-cmake" rmdir /s /q "build-cmake" & mkdir "build-cmake" & echo %COMPILER%>"build-cmake\.compiler")
if not exist "build-cmake\CMakeCache.txt" (
    "%CMAKE_EXE%" -S . -B build-cmake -G Ninja -DSONION_COMPILER=%COMPILER%
    if errorlevel 1 (rmdir /s /q "build-cmake" 2>nul & "%CMAKE_EXE%" -S . -B build-cmake -G "MinGW Makefiles" -DSONION_COMPILER=%COMPILER%)
    if errorlevel 1 goto :error
)
if /i "%MODE%"=="iso" ("%CMAKE_EXE%" --build build-cmake --target sonionos_all && python scripts\make_iso.py || goto :error & echo [READY] Built build\sonionOS.iso! && exit /b 0)
if /i "%MODE%"=="x86_64_bios" (
    "%CMAKE_EXE%" --build build-cmake --target x86_64_bios || goto :error
    if "%NO_RUN%"=="1" goto :done_ok
    goto :run_bios
)
if /i "%MODE%"=="x86_64_uefi" (
    "%CMAKE_EXE%" --build build-cmake --target x86_64_uefi || goto :error
    if "%NO_RUN%"=="1" goto :done_ok
    goto :run_uefi
)
goto :done_ok
echo [OK] Build finished (--no-run).
exit /b 0
:usage

:direct_build
if /i "%COMPILER%"=="clang" (set CC_CMD=clang --target=x86_64-w64-windows-gnu & set LD_LINK_FLAG=-fuse-ld=lld & set BIOS_LD=ld.lld -mi386pep & set OBJCPY=llvm-objcopy) else (set CC_CMD=gcc -m64 & set LD_LINK_FLAG= & set BIOS_LD=ld & set OBJCPY=objcopy)
set UFLAGS=-O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -Iuser -Ikernel\include -Ilib\include -Ikernel\include\libc
set USRCS=user\init.c user\ulibc\stdio.c user\ulibc\time.c user\ulibc\memory.c kernel\libc\string.c kernel\libc\stdlib.c kernel\libc\math.c kernel\libc\setjmp.c kernel\libc\locale_signal.c
%CC_CMD% %UFLAGS% %USRCS% %LD_LINK_FLAG% -nostdlib "-Wl,--disable-dynamicbase,--image-base,0x0,-T,user\user.ld" -o build\init.elf || goto :error
%OBJCPY% -O binary build\init.elf disk\system\init.bin || goto :error
set ZSH_LIBS=
if exist "sdk\lib\libzsh.a" if exist "build\zsh\src\Src\zsh_main.o" set ZSH_LIBS=build\zsh\src\Src\zsh_main.o sdk\lib\libzsh.a sdk\lib\termcap.o
set FT_SRCS=third_party\freetype\src\base\ftbase.c third_party\freetype\src\base\ftinit.c third_party\freetype\src\base\ftsystem.c third_party\freetype\src\base\ftdebug.c third_party\freetype\src\base\ftglyph.c third_party\freetype\src\base\ftbitmap.c third_party\freetype\src\base\ftstroke.c third_party\freetype\src\base\ftbbox.c third_party\freetype\src\base\ftmm.c third_party\freetype\src\truetype\truetype.c third_party\freetype\src\cff\cff.c third_party\freetype\src\sfnt\sfnt.c third_party\freetype\src\smooth\smooth.c third_party\freetype\src\psaux\psaux.c third_party\freetype\src\psnames\psnames.c third_party\freetype\src\pshinter\pshinter.c third_party\freetype\src\autofit\autofit.c
%CC_CMD% -O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -mno-red-zone -mno-avx -fno-tree-vectorize -mstackrealign -fno-asynchronous-unwind-tables -U_WIN32 -U_WIN64 -DFT2_BUILD_LIBRARY "-DFT_CONFIG_MODULES_H=<ftmodule.h>" "-DFT_CONFIG_OPTIONS_H=<ftoption.h>" -Iuser\ui -Ithird_party\freetype_cfg -Ithird_party\freetype\include -Iuser\apps\terminal -Isdk\include -Ikernel\include\libc user\ui\*.c user\ui\drivers\*.c user\apps\terminal\*.c lib\img\*.c user\ulibc\memory.c !FT_SRCS! sdk\lib\crt0.o sdk\lib\stdio.o sdk\lib\time.o kernel\libc\string.c kernel\libc\stdlib.c kernel\libc\math.c sdk\lib\setjmp.o sdk\lib\locale_signal.o !ZSH_LIBS! %LD_LINK_FLAG% -nostdlib "-Wl,--disable-dynamicbase,--image-base,0x0,-T,sdk\lib\child.ld" -o build\desktop.elf || goto :error
%OBJCPY% -O binary build\desktop.elf disk\system\desktop.son || goto :error
set KSRCS=kernel\arch\gdt.c kernel\arch\paging.c kernel\arch\syscall.c kernel\arch\vmm.c kernel\drivers\acpi.c kernel\drivers\battery.c kernel\drivers\ahci.c kernel\drivers\ata.c kernel\drivers\blockdev.c kernel\drivers\nvme.c kernel\drivers\pci.c kernel\drivers\audio.c kernel\drivers\usb_msc.c kernel\fs\fat32.c kernel\libc\memory.c lib\img\*.c kernel\libc\setjmp.c kernel\libc\string.c kernel\libc\time.c kernel\console.c kernel\splash.c kernel\kernel.c kernel\sched.c kernel\kbd_events.c kernel\panic.c
python scripts\embed_logo.py || goto :error
if /i "%MODE%"=="x86_64_uefi" (call :build_uefi || goto :error & if "%NO_RUN%"=="1" (echo [OK] Build finished ^(--no-run^). && exit /b 0) & goto :run_uefi
for /f "delims=" %%T in ('powershell -NoProfile -Command "$tz=[System.TimeZoneInfo]::Local; $s=[int]$tz.BaseUtcOffset.TotalSeconds; $a=($tz.StandardName -split ' ' | ForEach-Object {$_[0]}) -join ''; Write-Output ('TZ=' + $(if($s -ge 0){'+'}else{''}) + $s + ':' + $a)"') do set HOST_TZ=%%T)
if /i "%MODE%"=="x86_64_bios" (call :build_bios || goto :error & if "%NO_RUN%"=="1" (echo [OK] Build finished ^(--no-run^). && exit /b 0) & goto :run_bios
for /f "delims=" %%T in ('powershell -NoProfile -Command "$tz=[System.TimeZoneInfo]::Local; $s=[int]$tz.BaseUtcOffset.TotalSeconds; $a=($tz.StandardName -split ' ' | ForEach-Object {$_[0]}) -join ''; Write-Output ('TZ=' + $(if($s -ge 0){'+'}else{''}) + $s + ':' + $a)"') do set HOST_TZ=%%T)
if /i "%MODE%"=="iso" (call :build_uefi || goto :error && call :build_bios || goto :error && python scripts\make_iso.py || goto :error && echo [READY] Built build\sonionOS.iso! && exit /b 0)
goto :done_ok
echo [OK] Build finished (--no-run).
exit /b 0
:usage

:build_uefi
%CC_CMD% -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -mno-red-zone %LD_LINK_FLAG% -nostdlib "-Wl,--subsystem,10" -e efi_main -DSONION_KERNEL -Ikernel\include -Ilib\include -Ikernel\include\libc boot\uefi\main.c %KSRCS% -o disk\efi\boot\BOOTX64.EFI || exit /b 1
python scripts\sign_efi.py || exit /b 1 & exit /b 0

:build_bios
nasm -f bin boot\bios\boot.asm -o build\bios_boot.bin || exit /b 1
nasm -f win64 boot\bios\entry64.asm -o build\entry64.o || exit /b 1
for %%f in (boot\bios\bios_hal.c %KSRCS%) do (%CC_CMD% -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone -mno-avx -fno-tree-loop-distribute-patterns -DSONION_KERNEL -Ikernel\include -Ilib\include -Ikernel\include\libc -c %%f -o build\%%~nf.o || exit /b 1)
%BIOS_LD% --disable-dynamicbase --image-base 0x10000 -T boot\bios\bios.ld -o build\bios_kernel.elf build\entry64.o build\bios_hal.o build\acpi.o build\battery.o build\gdt.o build\paging.o build\syscall.o build\vmm.o build\ahci.o build\ata.o build\blockdev.o build\nvme.o build\pci.o build\audio.o build\usb_msc.o build\fat32.o build\memory.o build\img.o build\svg.o build\setjmp.o build\string.o build\time.o build\console.o build\splash.o build\kernel.o build\sched.o build\kbd_events.o build\panic.o || exit /b 1
python scripts\build_flat.py || exit /b 1 & exit /b 0
:run_uefi
%QEMU% -accel whpx,kernel-irqchip=off -accel tcg,thread=multi -cpu max -m 512M -device AC97 -nic user,model=rtl8139 -acpitable file=build\battery.aml -drive if=pflash,format=raw,readonly=on,file=%OVMF_CODE% -drive file=fat:rw:disk,format=raw -display sdl,grab-mod=lctrl-lalt -serial none & exit /b 0
:run_bios
%QEMU% -accel whpx,kernel-irqchip=off -accel tcg,thread=multi -cpu max -m 512M -device AC97 -nic user,model=rtl8139 -acpitable file=build\battery.aml -drive file=build\sonionos_bios.img,format=raw,if=ide,index=0 -drive file=fat:rw:disk,format=raw,if=ide,index=1 -display sdl,grab-mod=lctrl-lalt -serial none & exit /b 0
:done_ok
echo [OK] Build finished (--no-run).
exit /b 0
:usage
echo Usage: build.bat [x86_64_uefi ^| x86_64_bios ^| iso] [--compiler=gcc ^| --compiler=clang] [--no-run] & exit /b 1
:error
echo [ERROR] Build failed! & exit /b 1