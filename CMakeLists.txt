cmake_minimum_required(VERSION 3.25)
project(GTA6MapBlips LANGUAGES CXX)

if(DEFINED ENV{MODSDK_DIR} AND NOT "$ENV{MODSDK_DIR}" STREQUAL "")
    list(PREPEND CMAKE_PREFIX_PATH "$ENV{MODSDK_DIR}")
endif()

find_package(modsdk 1.7 CONFIG REQUIRED)

modsdk_add_mod(gta6mapblips
    SOURCES src/GTA6MapBlips.cpp
    MANIFEST mod.toml
    FILES poi.txt config.toml
)
