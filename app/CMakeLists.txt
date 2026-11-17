# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(grvl-zephyr-greeter-demo)

target_sources(app PRIVATE
  src/main.cpp
  src/usb_hid.c
  src/wall_clock.cpp
  src/analog_hands.cpp
  src/round_widgets.cpp
)

if(CONFIG_SDCARD_IMAGE)
  find_program(MKE2FS NAMES mke2fs mkfs.ext2 REQUIRED)
  find_program(TRUNCATE NAMES truncate REQUIRED)

  set(SDCARD_GENSCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/scripts/sdcard.sh)
  set(SDCARD_IMG_NAME zephyr.sdcard.img)
  set(SDCARD_IMG_FILE ${APPLICATION_BINARY_DIR}/zephyr/${SDCARD_IMG_NAME})

  file(GLOB_RECURSE ROMFS_FILES CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/romfs/*")

  add_custom_command(
    OUTPUT ${SDCARD_IMG_FILE}
    COMMAND ${SDCARD_GENSCRIPT} ${CONFIG_SDCARD_IMAGE_SIZE}
            ${CMAKE_CURRENT_SOURCE_DIR}/romfs ${APPLICATION_BINARY_DIR}
    DEPENDS ${SDCARD_GENSCRIPT} ${ROMFS_FILES}
    COMMENT "Generating SD card image ${SDCARD_IMG_NAME}")

  add_custom_target(sdcard DEPENDS ${SDCARD_IMG_FILE})

  add_dependencies(app sdcard)

  if(CONFIG_DISK_DRIVER_VIRTIO_BLK)
    # On QEMU the SD card is the board's virtio-blk disk, which QEMU opens from
    # this fixed file name. Zephyr's qemu_virtio_blk_disk target creates it as
    # an empty image, so this copy must run after it, otherwise the empty image
    # can end up replacing the generated one. The target has no output, so the
    # copy also happens when the image itself is already up to date.
    add_custom_target(sdcard_virtio_blk ALL
      COMMAND ${CMAKE_COMMAND} -E copy ${SDCARD_IMG_FILE}
              ${APPLICATION_BINARY_DIR}/zephyr/virtio_blk_disk.img
      DEPENDS sdcard
      COMMENT "Copying ${SDCARD_IMG_NAME} to the virtio-blk disk")
    if(TARGET qemu_virtio_blk_disk)
      add_dependencies(sdcard_virtio_blk qemu_virtio_blk_disk)
    endif()
    add_dependencies(app sdcard_virtio_blk)
  endif()
endif() # CONFIG_SDCARD_IMAGE
