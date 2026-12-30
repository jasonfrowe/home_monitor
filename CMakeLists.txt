cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_LIST_DIR}/tools/rp6502.cmake)

project(MY-RP6502-PROJECT C ASM)

add_executable(homemonitor)
rp6502_executable(homemonitor DATA default RESET default)
target_sources(homemonitor PRIVATE
    src/main.c
)
