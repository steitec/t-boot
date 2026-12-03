# T-Boot second stage bootloader (ESP-IDF v4.4.7, target esp32s3).
# Only the bootloader is used; the app in main/ is a placeholder that the
# IDF build system requires.
cmake_minimum_required(VERSION 3.5)
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(tboot_bootloader)
