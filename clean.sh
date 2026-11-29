#!/usr/bin/env bash
set -e

echo "=== Cleaning sonionOS compiled artifacts ==="

rm -rf build-cmake
rm -f build/*.o build/*.obj build/*.elf build/*.exe build/*.bin build/*.img build/*.iso build/*.png build/*.log
rm -f disk/EFI/BOOT/*.EFI
rm -f disk/USER/*.BIN disk/USER/*.SON
rm -f disk/SYSTEM/ICONS/*.BIN
rm -f kernel/include/boot_logo_data.h
rm -f project_tree.txt build_audit.txt

if [ "${1:-}" = "all" ]; then
    rm -rf build/zsh
    echo "[CLEAN] Removed all build artifacts including build/zsh."
else
    echo "[CLEAN] All compiled binaries, objects, and CMake cache removed!"
    echo "[INFO] Preserved build/zsh and sdk/lib/libzsh.a (run './clean.sh all' to wipe build/zsh too)."
fi