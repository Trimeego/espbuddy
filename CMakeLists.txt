cmake_minimum_required(VERSION 3.16)
# The board to build for (src/board.h); each environment in platformio.ini names one. Each board's image has its own
# project name, so a Buddy refuses another board's firmware (src/updater.cpp). The original board keeps "espbuddy",
# which Buddies in the field already run.
set(BUDDY_BOARD "s3-4848s040" CACHE STRING "The board to build for")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
if(BUDDY_BOARD STREQUAL "s3-4848s040")
  project(espbuddy)
else()
  project(espbuddy-${BUDDY_BOARD})
endif()
