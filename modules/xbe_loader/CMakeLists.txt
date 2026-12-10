cmake_minimum_required(VERSION 3.20)
project(XboxRuntimeXbeLoader LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "The XBE loader DLL requires Windows and MSVC.")
endif()

add_library(xbe_loader SHARED
  xbe_format.cpp
  xbe_loader.cpp
  xbe_loader.def
)
target_compile_features(xbe_loader PRIVATE cxx_std_17)
target_compile_definitions(xbe_loader PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(xbe_loader PRIVATE /W4 /permissive-)
target_include_directories(xbe_loader PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
set_target_properties(xbe_loader PROPERTIES
  OUTPUT_NAME "xbe_loader"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
)
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
  set_target_properties(xbe_loader PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/out"
    LIBRARY_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/out"
  )
endforeach()
