cmake_minimum_required(VERSION 3.20)
project(XboxRuntime LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "XboxRuntime host build requires Windows and MSVC.")
endif()

# All host DLLs and boot.exe are staged into one relocatable output directory.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")

add_subdirectory(modules/nv2a)
add_subdirectory(modules/xbox_kernel)
add_subdirectory(modules/xbox_storage)
add_subdirectory(modules/fatx)
add_subdirectory(modules/xdvdfs)
add_subdirectory(modules/audio)
add_subdirectory(modules/input)
add_subdirectory(modules/insignia_dns)
add_subdirectory(modules/xbe_loader)
add_subdirectory(main)
add_subdirectory(boot)
