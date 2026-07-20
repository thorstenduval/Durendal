cmake_minimum_required(VERSION 3.15)
project(Durendal CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Add source directory to include path
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/brew11/extracted_headers/Inc)

# Mac-specific search paths
if(APPLE)
    include_directories(/opt/local/include /opt/homebrew/include /usr/local/include)
    link_directories(/opt/local/lib /opt/homebrew/lib /usr/local/lib)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED sdl2)
pkg_check_modules(UNICORN REQUIRED unicorn)

add_executable(durendal
    src/main.cpp
    src/Cpu/unicorn_cpu.cpp
    src/Loader/bar_parser.cpp
    src/Loader/mif_parser.cpp
    src/Loader/mod_loader.cpp
    src/Bridge/hle_bridge.cpp
)

target_include_directories(durendal PRIVATE ${SDL2_INCLUDE_DIRS} ${UNICORN_INCLUDE_DIRS})
target_link_libraries(durendal PRIVATE ${SDL2_LIBRARIES} ${UNICORN_LIBRARIES})
