cmake_minimum_required(VERSION 3.20)
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(SONION_COMPILER "auto" CACHE STRING "Compiler toolchain: auto, gcc, or clang")
set_property(CACHE SONION_COMPILER PROPERTY STRINGS auto gcc clang)
string(TOLOWER "${SONION_COMPILER}" SONION_COMPILER)

# Prefer a real x86-64 GCC cross-compiler.
# If unavailable, automatically fall back to Clang cross-compilation.
if(SONION_COMPILER STREQUAL "auto")
    find_program(GCC_X64
        NAMES x86_64-w64-mingw32-gcc x86_64-elf-gcc
    )

    if(GCC_X64)
        set(SONION_COMPILER "gcc")
    else()
        set(SONION_COMPILER "clang")
    endif()
endif()

if(SONION_COMPILER STREQUAL "gcc")
    find_program(GCC_X64
        NAMES x86_64-w64-mingw32-gcc x86_64-elf-gcc
        REQUIRED
    )
    set(CMAKE_C_COMPILER "${GCC_X64}" CACHE FILEPATH "" FORCE)
    set(SONION_TARGET_FLAGS "-m64")
    set(SONION_USE_LLD FALSE)

elseif(SONION_COMPILER STREQUAL "clang")
    find_program(CLANG_BIN NAMES clang REQUIRED)
    set(CMAKE_C_COMPILER "${CLANG_BIN}" CACHE FILEPATH "" FORCE)
    set(CMAKE_C_COMPILER_TARGET "x86_64-w64-windows-gnu" CACHE STRING "" FORCE)
    set(SONION_TARGET_FLAGS "--target=x86_64-w64-windows-gnu")
    set(SONION_USE_LLD TRUE)

else()
    message(FATAL_ERROR "Invalid SONION_COMPILER: ${SONION_COMPILER}. Use auto, gcc, or clang.")
endif()

message(STATUS "SonionOS compiler: ${SONION_COMPILER}")
message(STATUS "SonionOS target flags: ${SONION_TARGET_FLAGS}")

project(sonionOS LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(SONION_USE_LLD)
    find_program(CMAKE_OBJCOPY NAMES llvm-objcopy x86_64-w64-mingw32-objcopy objcopy REQUIRED)
    find_program(CMAKE_LINKER NAMES ld.lld x86_64-w64-mingw32-ld ld REQUIRED)
else()
    find_program(CMAKE_OBJCOPY NAMES x86_64-w64-mingw32-objcopy objcopy llvm-objcopy REQUIRED)
    find_program(CMAKE_LINKER NAMES x86_64-w64-mingw32-ld ld ld.lld REQUIRED)
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
option(SONION_BUILD_BIOS "Build legacy BIOS version" OFF)

include(common)
include(x86_64_uefi)

if(SONION_BUILD_BIOS)
    include(x86_64_bios)
endif()

set(SONION_BUILD_TARGETS x86_64_uefi)

if(SONION_BUILD_BIOS)
    list(APPEND SONION_BUILD_TARGETS x86_64_bios)
endif()

add_custom_target(sonionos_all DEPENDS ${SONION_BUILD_TARGETS})