find_program(NASM_EXECUTABLE nasm REQUIRED)

set(OUT_BIOS_IMG "${BUILD_DIR}/sonionos_bios.img")
set(BIOS_BOOT_BIN "${BUILD_DIR}/bios_boot.bin")
set(BIOS_ENTRY_OBJ "${BUILD_DIR}/entry64.o")
set(BIOS_KERNEL_ELF "${BUILD_DIR}/bios_kernel.elf")
set(BIOS_KERNEL_BIN "${BUILD_DIR}/bios_kernel.bin")

add_library(sonion_bios_objs OBJECT
    "${CMAKE_SOURCE_DIR}/boot/bios/bios_hal.c"
    ${KERNEL_SOURCES}
)
add_dependencies(sonion_bios_objs sonion_logo)
target_compile_definitions(sonion_bios_objs PRIVATE SONION_KERNEL)
target_include_directories(sonion_bios_objs PRIVATE ${KERNEL_INCLUDES})
target_compile_options(sonion_bios_objs PRIVATE
    -O3 -ffast-math -ffreestanding
    -fno-stack-protector -mno-stack-arg-probe
    -fno-asynchronous-unwind-tables -fno-unwind-tables
    -mno-red-zone -mno-avx -fno-tree-loop-distribute-patterns
)

add_custom_command(
    OUTPUT "${BIOS_BOOT_BIN}"
    COMMAND "${NASM_EXECUTABLE}" -f bin "${CMAKE_SOURCE_DIR}/boot/bios/boot.asm" -o "${BIOS_BOOT_BIN}"
    DEPENDS "${CMAKE_SOURCE_DIR}/boot/bios/boot.asm"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    VERBATIM
)

add_custom_command(
    OUTPUT "${BIOS_ENTRY_OBJ}"
    COMMAND "${NASM_EXECUTABLE}" -f win64 "${CMAKE_SOURCE_DIR}/boot/bios/entry64.asm" -o "${BIOS_ENTRY_OBJ}"
    DEPENDS "${CMAKE_SOURCE_DIR}/boot/bios/entry64.asm"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    VERBATIM
)

add_custom_command(
    OUTPUT "${OUT_BIOS_IMG}"
    COMMAND ${CMAKE_LINKER} --disable-dynamicbase --image-base 0x10000
        -T "${CMAKE_SOURCE_DIR}/boot/bios/bios.ld"
        -o "${BIOS_KERNEL_ELF}"
        "${BIOS_ENTRY_OBJ}"
        $<TARGET_OBJECTS:sonion_bios_objs>
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/build_flat.py"
    DEPENDS
        "${BIOS_BOOT_BIN}"
        "${BIOS_ENTRY_OBJ}"
        sonion_bios_objs
        "${CMAKE_SOURCE_DIR}/boot/bios/bios.ld"
        "${CMAKE_SOURCE_DIR}/scripts/build_flat.py"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS VERBATIM
)

add_custom_target(x86_64_bios
    DEPENDS sonion_init sonion_desktop "${OUT_BIOS_IMG}"
)