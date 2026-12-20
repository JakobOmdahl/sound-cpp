cmake_minimum_required(VERSION 3.23)

project(sound)

set(CMAKE_CXX_STANDARD 17)

add_executable(sound)

target_sources(sound
    PRIVATE
        sound.cpp)

find_package(PkgConfig REQUIRED)

# PortAudio
pkg_check_modules(PORTAUDIO REQUIRED IMPORTED_TARGET portaudio-2.0)
target_link_libraries(sound PRIVATE PkgConfig::PORTAUDIO)

# SFML
pkg_check_modules(SFML REQUIRED IMPORTED_TARGET sfml-graphics)
target_link_libraries(sound PRIVATE PkgConfig::SFML)
