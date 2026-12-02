@echo off
setlocal
echo === Cleaning sonionOS compiled artifacts ===
if exist "build-cmake" rmdir /s /q "build-cmake"
if exist "build" (
    del /q "build\*.o" "build\*.obj" "build\*.elf" "build\*.exe" "build\*.bin" "build\*.img" "build\*.iso" "build\*.png" "build\*.log" 2>nul
    if /i "%~1"=="all" if exist "build\zsh" rmdir /s /q "build\zsh"
)
del /q "disk\efi\boot\*.efi" 2>nul
del /q "disk\system\*.bin" "disk\system\*.son" 2>nul
del /q "disk\system\icons\*.bin" 2>nul
del /q "kernel\include\boot_logo_data.h" 2>nul
del /q "project_tree.txt" "build_audit.txt" 2>nul
echo [CLEAN] All compiled binaries, objects, and CMake cache removed!