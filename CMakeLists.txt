# EnviroGuard - Smart Environmental Data Logger (EGB 4143 RTES project)
cmake_minimum_required(VERSION 3.16)

# Firmware version: shown on the OLED at boot and in the RainMaker dashboard.
# Increase it (e.g. 1.0.1) before building an image for an OTA update.
set(PROJECT_VER "1.0.2")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(EnviroGuard)
