set(BUILD_DIR "${CMAKE_SOURCE_DIR}/build")
set(OUT_INIT "${CMAKE_SOURCE_DIR}/disk/system/init.bin")
set(OUT_DESKTOP "${CMAKE_SOURCE_DIR}/disk/system/desktop.son")
set(INIT_ELF "${BUILD_DIR}/init.elf")
set(DESKTOP_ELF "${BUILD_DIR}/desktop.elf")

file(MAKE_DIRECTORY "${CMAKE_SOURCE_DIR}/disk/efi/boot" "${CMAKE_SOURCE_DIR}/disk/system/icons" "${CMAKE_SOURCE_DIR}/disk/apps" "${CMAKE_SOURCE_DIR}/disk/home" "${CMAKE_SOURCE_DIR}/disk/cache" "${BUILD_DIR}")

set(COMMON_C_FLAGS ${SONION_TARGET_FLAGS} -O2 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone -mno-avx -fno-tree-vectorize -fno-tree-loop-distribute-patterns -mstackrealign)
set(LINK_FUSE_FLAG "")
if(SONION_USE_LLD)
    set(LINK_FUSE_FLAG "-fuse-ld=lld")
endif()

set(KERNEL_INCLUDES "${CMAKE_SOURCE_DIR}/kernel/include" "${CMAKE_SOURCE_DIR}/lib/include" "${CMAKE_SOURCE_DIR}/kernel/include/libc")
set(KERNEL_SOURCES
    "${CMAKE_SOURCE_DIR}/kernel/arch/gdt.c" "${CMAKE_SOURCE_DIR}/kernel/arch/paging.c" "${CMAKE_SOURCE_DIR}/kernel/arch/syscall.c" "${CMAKE_SOURCE_DIR}/kernel/arch/vmm.c"
    "${CMAKE_SOURCE_DIR}/kernel/drivers/acpi.c" "${CMAKE_SOURCE_DIR}/kernel/drivers/battery.c" "${CMAKE_SOURCE_DIR}/kernel/drivers/ahci.c" "${CMAKE_SOURCE_DIR}/kernel/drivers/ata.c"
    "${CMAKE_SOURCE_DIR}/kernel/drivers/blockdev.c" "${CMAKE_SOURCE_DIR}/kernel/drivers/nvme.c" "${CMAKE_SOURCE_DIR}/kernel/drivers/pci.c" "${CMAKE_SOURCE_DIR}/kernel/drivers/audio.c" "kernel/drivers/net.c"
    "${CMAKE_SOURCE_DIR}/kernel/drivers/usb_msc.c" "${CMAKE_SOURCE_DIR}/kernel/fs/fat32.c" "${CMAKE_SOURCE_DIR}/kernel/libc/memory.c" "${CMAKE_SOURCE_DIR}/lib/img/img.c"
    "${CMAKE_SOURCE_DIR}/kernel/libc/setjmp.c" "${CMAKE_SOURCE_DIR}/kernel/libc/string.c" "${CMAKE_SOURCE_DIR}/kernel/libc/time.c" "${CMAKE_SOURCE_DIR}/kernel/console.c"
    "${CMAKE_SOURCE_DIR}/kernel/splash.c" "${CMAKE_SOURCE_DIR}/kernel/kernel.c" "${CMAKE_SOURCE_DIR}/kernel/sched.c" "${CMAKE_SOURCE_DIR}/kernel/kbd_events.c" "${CMAKE_SOURCE_DIR}/kernel/panic.c"
)

add_custom_command(OUTPUT "${CMAKE_SOURCE_DIR}/kernel/include/boot_logo_data.h"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/embed_logo.py"
    DEPENDS "${CMAKE_SOURCE_DIR}/scripts/embed_logo.py" "${CMAKE_SOURCE_DIR}/assets/logo.png"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" VERBATIM)
add_custom_target(sonion_logo DEPENDS "${CMAKE_SOURCE_DIR}/kernel/include/boot_logo_data.h")

add_library(sonion_init_objs OBJECT
    "${CMAKE_SOURCE_DIR}/user/init.c" "${CMAKE_SOURCE_DIR}/user/ulibc/stdio.c" "${CMAKE_SOURCE_DIR}/user/ulibc/time.c" "${CMAKE_SOURCE_DIR}/user/ulibc/memory.c" "user/net/tls.c"
    "${CMAKE_SOURCE_DIR}/kernel/libc/string.c" "${CMAKE_SOURCE_DIR}/kernel/libc/stdlib.c" "${CMAKE_SOURCE_DIR}/kernel/libc/math.c" "${CMAKE_SOURCE_DIR}/lib/img/img.c" "${CMAKE_SOURCE_DIR}/lib/img/svg.c" "${CMAKE_SOURCE_DIR}/user/ulibc/memory.c" "user/net/tls.c" "${CMAKE_SOURCE_DIR}/kernel/libc/setjmp.c" "${CMAKE_SOURCE_DIR}/kernel/libc/locale_signal.c")
target_compile_options(sonion_init_objs PRIVATE ${COMMON_C_FLAGS} -U_WIN32 -U_WIN64)
target_include_directories(sonion_init_objs PRIVATE "${CMAKE_SOURCE_DIR}/user" ${KERNEL_INCLUDES})

add_custom_command(OUTPUT "${OUT_INIT}"
    COMMAND ${CMAKE_C_COMPILER} ${SONION_USER_TARGET_FLAGS} ${LINK_FUSE_FLAG} -nostdlib "-Wl,-T,${CMAKE_SOURCE_DIR}/user/user.ld" $<TARGET_OBJECTS:sonion_init_objs> -o "${INIT_ELF}"
    COMMAND ${CMAKE_OBJCOPY} -O binary "${INIT_ELF}" "${OUT_INIT}"
    DEPENDS sonion_init_objs $<TARGET_OBJECTS:sonion_init_objs> "${CMAKE_SOURCE_DIR}/user/user.ld" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" COMMAND_EXPAND_LISTS VERBATIM)
add_custom_target(sonion_init DEPENDS "${OUT_INIT}")

file(GLOB DESKTOP_UI_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/user/ui/*.c" "${CMAKE_SOURCE_DIR}/user/ui/drivers/*.c" "${CMAKE_SOURCE_DIR}/user/apps/terminal/*.c")
set(FT_DIR "${CMAKE_SOURCE_DIR}/third_party/freetype/src")
add_library(sonion_freetype_objs OBJECT
    "${FT_DIR}/base/ftbase.c" "${FT_DIR}/base/ftinit.c" "${FT_DIR}/base/ftsystem.c" "${FT_DIR}/base/ftdebug.c"
    "${FT_DIR}/base/ftglyph.c" "${FT_DIR}/base/ftbitmap.c" "${FT_DIR}/base/ftstroke.c"
    "${FT_DIR}/base/ftbbox.c" "${FT_DIR}/base/ftmm.c"
    "${FT_DIR}/truetype/truetype.c" "${FT_DIR}/cff/cff.c" "${FT_DIR}/sfnt/sfnt.c"
    "${FT_DIR}/smooth/smooth.c" "${FT_DIR}/psaux/psaux.c" "${FT_DIR}/psnames/psnames.c"
    "${FT_DIR}/pshinter/pshinter.c" "${FT_DIR}/autofit/autofit.c"
)
target_include_directories(sonion_freetype_objs PRIVATE
    "${CMAKE_SOURCE_DIR}/third_party/freetype_cfg"
    "${CMAKE_SOURCE_DIR}/third_party/freetype/include"
    "${CMAKE_SOURCE_DIR}/sdk/include"
    "${CMAKE_SOURCE_DIR}/kernel/include/libc"
)
target_compile_options(sonion_freetype_objs PRIVATE
    ${COMMON_C_FLAGS} -U_WIN32 -U_WIN64 -DFT2_BUILD_LIBRARY
    "-DFT_CONFIG_MODULES_H=<ftmodule.h>" "-DFT_CONFIG_OPTIONS_H=<ftoption.h>"
    -Wno-attributes -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare -Wno-maybe-uninitialized
)
add_library(sonion_desktop_objs OBJECT ${DESKTOP_UI_SOURCES} "${CMAKE_SOURCE_DIR}/kernel/libc/string.c" "${CMAKE_SOURCE_DIR}/kernel/libc/stdlib.c" "${CMAKE_SOURCE_DIR}/kernel/libc/math.c" "${CMAKE_SOURCE_DIR}/lib/img/img.c" "${CMAKE_SOURCE_DIR}/lib/img/svg.c" "${CMAKE_SOURCE_DIR}/user/ulibc/memory.c" "user/net/tls.c")
target_compile_options(sonion_desktop_objs PRIVATE ${COMMON_C_FLAGS} -U_WIN32 -U_WIN64)
target_include_directories(sonion_desktop_objs PRIVATE "${CMAKE_SOURCE_DIR}/user/ui" "${CMAKE_SOURCE_DIR}/third_party/freetype_cfg" "${CMAKE_SOURCE_DIR}/third_party/freetype/include" "${CMAKE_SOURCE_DIR}/user/apps/terminal" "${CMAKE_SOURCE_DIR}/sdk/include" "${CMAKE_SOURCE_DIR}/kernel/include/libc")

set(DESKTOP_SDK_LIBS "${CMAKE_SOURCE_DIR}/sdk/lib/crt0.o" "${CMAKE_SOURCE_DIR}/sdk/lib/stdio.o" "${CMAKE_SOURCE_DIR}/sdk/lib/time.o" "${CMAKE_SOURCE_DIR}/sdk/lib/setjmp.o" "${CMAKE_SOURCE_DIR}/sdk/lib/locale_signal.o")
if(EXISTS "${CMAKE_SOURCE_DIR}/sdk/lib/libzsh.a" AND EXISTS "${CMAKE_SOURCE_DIR}/build/zsh/src/Src/zsh_main.o")
    list(APPEND DESKTOP_SDK_LIBS "${CMAKE_SOURCE_DIR}/build/zsh/src/Src/zsh_main.o" "${CMAKE_SOURCE_DIR}/sdk/lib/libzsh.a" "${CMAKE_SOURCE_DIR}/sdk/lib/termcap.o")
endif()

add_custom_command(OUTPUT "${OUT_DESKTOP}"
    COMMAND ${CMAKE_C_COMPILER} ${SONION_TARGET_FLAGS} ${LINK_FUSE_FLAG} -nostdlib "-Wl,--disable-dynamicbase,--image-base,0x0,-T,${CMAKE_SOURCE_DIR}/sdk/lib/child.ld" $<TARGET_OBJECTS:sonion_desktop_objs> $<TARGET_OBJECTS:sonion_freetype_objs> ${DESKTOP_SDK_LIBS} -o "${DESKTOP_ELF}"
    COMMAND ${CMAKE_OBJCOPY} -O binary "${DESKTOP_ELF}" "${OUT_DESKTOP}"
    DEPENDS sonion_desktop_objs $<TARGET_OBJECTS:sonion_desktop_objs> $<TARGET_OBJECTS:sonion_freetype_objs> "${CMAKE_SOURCE_DIR}/sdk/lib/child.ld" ${DESKTOP_SDK_LIBS} WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" COMMAND_EXPAND_LISTS VERBATIM)
add_custom_target(sonion_desktop DEPENDS "${OUT_DESKTOP}")
add_custom_target(sonion_sync_assets ALL
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/sync_assets.py"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Refreshing disk/system assets from assets/"
)