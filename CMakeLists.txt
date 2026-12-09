cmake_minimum_required(VERSION 3.15)
project(Durendal CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(UNICORN REQUIRED unicorn)

# Regenerate interface vtable layouts from the SDK headers when they change.
set(SDK_INC ${CMAKE_SOURCE_DIR}/brew11/extracted_headers/Inc)
if(EXISTS ${SDK_INC}/AEE.h)
  add_custom_command(OUTPUT ${CMAKE_SOURCE_DIR}/src/Brew/Vtables.inc ${CMAKE_SOURCE_DIR}/src/Brew/HelperNames.inc
    COMMAND python3 ${CMAKE_SOURCE_DIR}/tools/gen_vtables.py ${SDK_INC} ${CMAKE_SOURCE_DIR}/src/Brew/Vtables.inc
    DEPENDS ${CMAKE_SOURCE_DIR}/tools/gen_vtables.py ${SDK_INC}/AEE.h ${SDK_INC}/AEEShell.h
    COMMENT "Generating BREW vtable layouts")
endif()

add_executable(durendal
  src/main.mm
  src/Core/Cpu.cpp
  src/Brew/Runtime.cpp
  src/Brew/Helpers.cpp
  src/Brew/Shell.cpp
  src/Brew/Files.cpp
  src/Brew/Misc.cpp
  src/Brew/Database.cpp
  src/Brew/Controls.cpp
  src/Brew/Bar.cpp
  src/Brew/Game.cpp
  src/Platform/Display.mm
  src/Platform/Sound.mm
  src/Platform/Headless.cpp
  src/Platform/App.mm
)
target_include_directories(durendal PRIVATE src ${UNICORN_INCLUDE_DIRS})
target_link_directories(durendal PRIVATE ${UNICORN_LIBRARY_DIRS})
target_link_libraries(durendal PRIVATE ${UNICORN_LIBRARIES}
  "-framework Cocoa" "-framework CoreGraphics" "-framework CoreText" "-framework ImageIO"
  "-framework AVFoundation" "-framework AudioToolbox" "-framework QuartzCore" "-framework CoreFoundation" "-framework UniformTypeIdentifiers")
target_compile_options(durendal PRIVATE -Wall -Wno-unused-lambda-capture -Wno-deprecated-declarations)
set_source_files_properties(src/main.mm src/Platform/Display.mm src/Platform/Sound.mm src/Platform/App.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
