#!/usr/bin/env bash
set -e
echo "=== Cleaning sonionOS compiled artifacts ==="
rm -rf build-cmake
rm -f build/*.o build/*.obj build/*.elf build/*.exe build/*.bin build/*.img build/*.iso build/*.png build/*.log
rm -f disk/efi/boot/*.efi disk/system/*.bin disk/system/*.son disk/system/icons/*.bin
rm -f kernel/include/boot_logo_data.h project_tree.txt build_audit.txt
[ "${1:-}" = "all" ] && rm -rf build/zsh
echo "[CLEAN] All compiled binaries, objects, and CMake cache removed!"