# Cross compile for the Raspberry Pi Zero / Zero W (ARM1176JZF-S, ARMv6, VFPv2, hard float) with clang
# against a Raspbian sysroot. The binary also runs on the Pi 1, and on a Pi Zero 2 W running 32-bit
# Raspberry Pi OS. Used inside the container made from scripts/containers/Containerfile.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(RPI_SYSROOT /opt/sysroot-armv6 CACHE PATH "Raspbian sysroot")
set(CMAKE_SYSROOT ${RPI_SYSROOT})

set(triple arm-linux-gnueabihf)
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_ASM_COMPILER clang)
set(CMAKE_C_COMPILER_TARGET ${triple})
set(CMAKE_CXX_COMPILER_TARGET ${triple})
set(CMAKE_ASM_COMPILER_TARGET ${triple})

# The sysroot holds the armv6 libgcc, libstdc++ and crt files, so point clang at its gcc install.
set(arch_flags "-mcpu=arm1176jzf-s -mfpu=vfp -mfloat-abi=hard -marm --gcc-toolchain=${RPI_SYSROOT}/usr")
set(CMAKE_C_FLAGS_INIT "${arch_flags}")
set(CMAKE_CXX_FLAGS_INIT "${arch_flags}")
set(CMAKE_ASM_FLAGS_INIT "${arch_flags}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")

set(CMAKE_AR arm-linux-gnueabihf-ar CACHE FILEPATH "")
set(CMAKE_RANLIB arm-linux-gnueabihf-ranlib CACHE FILEPATH "")

set(CMAKE_FIND_ROOT_PATH ${RPI_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
