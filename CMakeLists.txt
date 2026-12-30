cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_LIST_DIR}/tools/rp6502.cmake)

project(homemonitor C CXX ASM)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_executable(homemonitor)

# The names in src/xram.h must be even addresses.
rp6502_align(homemonitor "XRAM_.*")

# Made by tools/gen_art.py
rp6502_asset(homemonitor XRAM(XRAM_TITLE_FONT) images/title_font.bin)
rp6502_asset(homemonitor XRAM(XRAM_UI_FONT) images/ui_font.bin)

rp6502_asset(homemonitor help src/help.txt)
rp6502_asset(homemonitor demo.txt demo/demo.txt)
rp6502_asset(homemonitor weather.xml demo/weather.xml)
rp6502_asset(homemonitor news.xml demo/news.xml)

rp6502_executable(homemonitor DATA default RESET default)

rp6502_web(homemonitor)

target_sources(homemonitor PRIVATE
    src/main.c
    src/feeds.c
    src/input.c
    src/stage.c
    src/story.c
    src/text.c
    src/ui.c
)

target_compile_options(homemonitor PRIVATE $<$<COMPILE_LANGUAGE:C>:-O2> -Wall -Wextra)
