cmake_minimum_required(VERSION 3.16)

set(IDF_TARGET esp32s3)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

set(PROJECT_VER "2")
project(esp32s3_monitor_c)

# The image partition is mounted read-only by pic_process_init().
fatfs_create_rawflash_image(images "${CMAKE_CURRENT_LIST_DIR}/assets" FLASH_IN_PROJECT)
# 把assets 目录里的内容放到 FAT 镜像的根目录
# FLASH_IN_PROJECT 让 idf.py flash 一并烧录这个镜像