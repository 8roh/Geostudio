cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
project(Geostudio VERSION 1.0.0)

option(GEOSTUDIO_SELFTEST "Build the in-game self test" OFF)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
if (GEOSTUDIO_SELFTEST)
    list(APPEND SOURCES tests/ingame.cpp)
endif()
add_library(${PROJECT_NAME} SHARED ${SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE src src/tinker/include)
if (GEOSTUDIO_SELFTEST) # only where it is used, so that switching does not compile everything again
    set_source_files_properties(src/gaps/gaps.cpp src/studio/window.cpp src/structures/structures.cpp src/pages/settings.cpp src/pages/search.cpp src/editor/clean.cpp src/look/theme.cpp tests/ingame.cpp PROPERTIES COMPILE_DEFINITIONS GEOSTUDIO_SELFTEST)
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set")
endif()
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})
