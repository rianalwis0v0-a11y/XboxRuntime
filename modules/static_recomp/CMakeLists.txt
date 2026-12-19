cmake_minimum_required(VERSION 3.20)
project(XboxRuntimeStaticRecomp LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "The static recompilation host requires Windows and MSVC.")
endif()

add_library(static_recomp SHARED static_recomp.cpp static_recomp_api.h
  ../xbe_loader/xbe_backend_api.h)
target_include_directories(static_recomp PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../xbe_loader")
target_compile_features(static_recomp PRIVATE cxx_std_17)
target_compile_definitions(static_recomp PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(static_recomp PRIVATE /W4 /permissive-)
set_target_properties(static_recomp PROPERTIES
  OUTPUT_NAME "static_recomp"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
  set_target_properties(static_recomp PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/out"
    LIBRARY_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/out")
endforeach()
