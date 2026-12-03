set(OUT_EFI "${CMAKE_SOURCE_DIR}/disk/efi/boot/bootx64.efi")
add_library(sonion_uefi_objs OBJECT "${CMAKE_SOURCE_DIR}/boot/uefi/main.c" ${KERNEL_SOURCES})
add_dependencies(sonion_uefi_objs sonion_logo)
target_compile_definitions(sonion_uefi_objs PRIVATE SONION_KERNEL)
target_include_directories(sonion_uefi_objs PRIVATE ${KERNEL_INCLUDES})
target_compile_options(sonion_uefi_objs PRIVATE ${SONION_UEFI_TARGET_FLAGS} -O3 -ffast-math -ffreestanding -fno-stack-protector -mno-stack-arg-probe -fshort-wchar -mno-red-zone)

add_custom_command(OUTPUT "${OUT_EFI}"
    COMMAND ${CMAKE_C_COMPILER} ${SONION_UEFI_TARGET_FLAGS} ${LINK_FUSE_FLAG} -nostdlib "-Wl,--subsystem,10" -e efi_main $<TARGET_OBJECTS:sonion_uefi_objs> -o "${OUT_EFI}"
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/scripts/sign_efi.py"
    DEPENDS sonion_uefi_objs $<TARGET_OBJECTS:sonion_uefi_objs> "${CMAKE_SOURCE_DIR}/scripts/sign_efi.py" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" COMMAND_EXPAND_LISTS VERBATIM)
add_custom_target(x86_64_uefi DEPENDS sonion_init sonion_desktop "${OUT_EFI}")