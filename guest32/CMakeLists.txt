cmake_minimum_required(VERSION 3.20)
project(XboxGuest32 LANGUAGES CXX)
if(NOT WIN32 OR NOT MSVC)
  message(FATAL_ERROR "XboxGuest32 currently requires the MSVC Windows toolchain.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "xbe_guest32 must be configured with the Win32/x86 toolchain.")
endif()
add_executable(xbe_guest32 guest32.cpp thread_compat.cpp privileged_instruction.cpp kernel_gpu_service.cpp kernel_gpu_mmio.cpp kernel_compat.cpp kernel_crypto.cpp kernel_time.cpp kernel_object_reference.cpp kernel_memory.cpp kernel_physical_memory.cpp kernel_object_manager.cpp kernel_system.cpp kernel_nvsettings.cpp kernel_thread_exports.cpp kernel_io_completion.cpp kernel_io_exports.cpp kernel_filesystem_bridge.cpp kernel_directory_objects.cpp network_compat.cpp xnet_compat.cpp directsound_compat.cpp guest_api_registry.cpp kernel_storage_mounts.cpp)
target_sources(xbe_guest32 PRIVATE
  ../modules/fatx/include/fatx.cpp
  ../modules/fatx/fatx_provider.cpp
  ../modules/xdvdfs/xdvdfs.cpp
  ../modules/xdvdfs/xdvdfs_provider.cpp
)
target_include_directories(xbe_guest32 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/.."
  "${CMAKE_CURRENT_SOURCE_DIR}/../modules/fatx/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/../modules/xdvdfs"
)
target_compile_features(xbe_guest32 PRIVATE cxx_std_17)
target_compile_definitions(xbe_guest32 PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX XBOX_KERNEL_COMPAT_HAS_KEQUERYSYSTEMTIME XBOX_FS_PROVIDER_TEST)
target_compile_options(xbe_guest32 PRIVATE /W4 /permissive-)
target_link_libraries(xbe_guest32 PRIVATE ws2_32 iphlpapi bcrypt)
target_link_options(xbe_guest32 PRIVATE /BASE:0x70000000 /DYNAMICBASE:NO)
target_link_options(xbe_guest32 PRIVATE /LARGEADDRESSAWARE)
set_target_properties(xbe_guest32 PROPERTIES OUTPUT_NAME "xbe_guest32"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out")
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
  set_target_properties(xbe_guest32 PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${config} "${CMAKE_BINARY_DIR}/out")
endforeach()


# Run the XNet/XSocket transport contract tests in the same x86 toolchain.
enable_testing()

# Validate Xbox KTHREAD layout and PsCreateSystemThreadEx startup semantics.
add_executable(thread_compat_smoke
  ../tests/thread_compat_smoke.cpp
  thread_compat.cpp
)
target_include_directories(thread_compat_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(thread_compat_smoke PRIVATE cxx_std_17)
target_compile_definitions(thread_compat_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(thread_compat_smoke PRIVATE /W4 /permissive-)
add_test(NAME thread_compat_smoke COMMAND thread_compat_smoke)

# Exercise the narrowly scoped Pentium III RDMSR compatibility path.
add_executable(privileged_instruction_smoke
  ../tests/privileged_instruction_smoke.cpp
  privileged_instruction.cpp
)
target_include_directories(privileged_instruction_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(privileged_instruction_smoke PRIVATE cxx_std_17)
target_compile_definitions(privileged_instruction_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(privileged_instruction_smoke PRIVATE /W4 /permissive-)
add_test(NAME privileged_instruction_smoke COMMAND privileged_instruction_smoke)
add_executable(network_smoke
  ../tests/network_smoke.cpp
  network_compat.cpp
  xnet_compat.cpp
)
target_include_directories(network_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(network_smoke PRIVATE cxx_std_17)
target_compile_definitions(network_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(network_smoke PRIVATE /W4 /permissive-)
target_link_libraries(network_smoke PRIVATE ws2_32 iphlpapi bcrypt)
add_test(NAME network_smoke COMMAND network_smoke)

# Verify the name-based API registry returns callable x86 XNet/XSocket entries.
add_executable(guest_api_registry_smoke
  ../tests/guest_api_registry_smoke.cpp
  guest_api_registry.cpp
  network_compat.cpp
  xnet_compat.cpp
  directsound_compat.cpp
)
target_include_directories(guest_api_registry_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(guest_api_registry_smoke PRIVATE cxx_std_17)
target_compile_definitions(guest_api_registry_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(guest_api_registry_smoke PRIVATE /W4 /permissive-)
target_link_libraries(guest_api_registry_smoke PRIVATE ws2_32 iphlpapi bcrypt)
add_test(NAME guest_api_registry_smoke COMMAND guest_api_registry_smoke)


# Guest physical RAM mapping, permission-aware VA-to-PA translation and teardown.
add_executable(kernel_physical_memory_smoke
  ../tests/kernel_physical_memory_smoke.cpp
  kernel_physical_memory.cpp
)
target_include_directories(kernel_physical_memory_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_physical_memory_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_physical_memory_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_physical_memory_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_physical_memory_smoke COMMAND kernel_physical_memory_smoke)

# Execute the x86 guest-facing memory/object entry points with their real stdcall ABI.
add_executable(kernel_memory_guest_smoke
  ../tests/kernel_memory_guest_smoke.cpp
  kernel_memory.cpp
  kernel_object_manager.cpp
)
target_include_directories(kernel_memory_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_memory_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_memory_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_memory_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_memory_guest_smoke COMMAND kernel_memory_guest_smoke)

add_executable(kernel_handle_guest_smoke
  ../tests/kernel_handle_guest_smoke.cpp
  kernel_memory.cpp
  kernel_object_manager.cpp
)
target_include_directories(kernel_handle_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_handle_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_handle_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_handle_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_handle_guest_smoke COMMAND kernel_handle_guest_smoke)

# x86 guest ABI and known-answer tests for the implemented Xbox crypto exports.
add_executable(kernel_crypto_guest_smoke
  ../tests/kernel_crypto_guest_smoke.cpp
  kernel_crypto.cpp
)
target_include_directories(kernel_crypto_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_crypto_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_crypto_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_crypto_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_crypto_guest_smoke COMMAND kernel_crypto_guest_smoke)

# x86 guest ABI tests for virtualized NtSetSystemTime/KeQuerySystemTime.
add_executable(kernel_time_guest_smoke
  ../tests/kernel_time_guest_smoke.cpp
  kernel_time.cpp
)
target_include_directories(kernel_time_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_time_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_time_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_time_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_time_guest_smoke COMMAND kernel_time_guest_smoke)

# x86 fastcall tests for ObfReferenceObject/ObfDereferenceObject lifetime.
add_executable(kernel_object_reference_guest_smoke
  ../tests/kernel_object_reference_guest_smoke.cpp
  kernel_object_reference.cpp
  kernel_object_manager.cpp
)
target_include_directories(kernel_object_reference_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_object_reference_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_object_reference_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_object_reference_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_object_reference_guest_smoke COMMAND kernel_object_reference_guest_smoke)


# Guest ABI tests for system statistics, symbolic links, and shutdown notifications.
add_executable(kernel_system_guest_smoke ../tests/kernel_system_guest_smoke.cpp kernel_system.cpp)
target_include_directories(kernel_system_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_system_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_system_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_system_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_system_guest_smoke COMMAND kernel_system_guest_smoke)

add_executable(kernel_io_guest_smoke ../tests/kernel_io_guest_smoke.cpp kernel_system.cpp)
target_include_directories(kernel_io_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_io_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_io_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_io_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_io_guest_smoke COMMAND kernel_io_guest_smoke)

add_executable(kernel_notification_guest_smoke ../tests/kernel_notification_guest_smoke.cpp kernel_system.cpp)
target_include_directories(kernel_notification_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_notification_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_notification_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_notification_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_notification_guest_smoke COMMAND kernel_notification_guest_smoke)

# Guest ABI coverage for nonvolatile settings, thread exports, I/O completion,
# directory objects, and the combined Group A export dispatcher.
add_executable(kernel_nvsettings_guest_smoke ../tests/kernel_nvsettings_guest_smoke.cpp kernel_nvsettings.cpp)
target_include_directories(kernel_nvsettings_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_nvsettings_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_nvsettings_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_nvsettings_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_nvsettings_guest_smoke COMMAND kernel_nvsettings_guest_smoke)

add_executable(kernel_thread_exports_guest_smoke ../tests/kernel_thread_exports_guest_smoke.cpp kernel_thread_exports.cpp)
target_include_directories(kernel_thread_exports_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_thread_exports_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_thread_exports_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_thread_exports_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_thread_exports_guest_smoke COMMAND kernel_thread_exports_guest_smoke)

add_executable(kernel_io_completion_guest_smoke ../tests/kernel_io_completion_guest_smoke.cpp kernel_io_completion.cpp kernel_object_manager.cpp)
target_include_directories(kernel_io_completion_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_io_completion_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_io_completion_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_io_completion_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_io_completion_guest_smoke COMMAND kernel_io_completion_guest_smoke)

add_executable(kernel_directory_object_guest_smoke ../tests/kernel_directory_object_guest_smoke.cpp kernel_directory_objects.cpp kernel_object_manager.cpp)
target_include_directories(kernel_directory_object_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_directory_object_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_directory_object_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_directory_object_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_directory_object_guest_smoke COMMAND kernel_directory_object_guest_smoke)

add_executable(kernel_io_group_a_guest_smoke
  ../tests/kernel_io_group_a_guest_smoke.cpp
  kernel_compat.cpp kernel_gpu_service.cpp kernel_gpu_mmio.cpp kernel_filesystem_bridge.cpp kernel_system.cpp kernel_time.cpp kernel_nvsettings.cpp kernel_memory.cpp kernel_physical_memory.cpp
  kernel_object_manager.cpp kernel_object_reference.cpp kernel_thread_exports.cpp kernel_io_completion.cpp
  kernel_io_exports.cpp kernel_directory_objects.cpp kernel_crypto.cpp network_compat.cpp xnet_compat.cpp directsound_compat.cpp guest_api_registry.cpp
  thread_compat.cpp privileged_instruction.cpp
  ../modules/fatx/include/fatx.cpp ../modules/fatx/fatx_provider.cpp
  ../modules/xdvdfs/xdvdfs.cpp ../modules/xdvdfs/xdvdfs_provider.cpp
)
target_include_directories(kernel_io_group_a_guest_smoke PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/.."
  "${CMAKE_CURRENT_SOURCE_DIR}/../modules/fatx"
  "${CMAKE_CURRENT_SOURCE_DIR}/../modules/xdvdfs"
)
target_compile_features(kernel_io_group_a_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_io_group_a_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX XBOX_KERNEL_COMPAT_HAS_KEQUERYSYSTEMTIME XBOX_FS_PROVIDER_TEST)
target_compile_options(kernel_io_group_a_guest_smoke PRIVATE /W4 /permissive-)
target_link_libraries(kernel_io_group_a_guest_smoke PRIVATE ws2_32 iphlpapi bcrypt)
add_test(NAME kernel_io_group_a_guest_smoke COMMAND kernel_io_group_a_guest_smoke)

# Exercise real FATX and XDVDFS providers through the shared kernel bridge.
add_executable(kernel_filesystem_provider_smoke
  ../tests/kernel_filesystem_provider_smoke.cpp
  kernel_filesystem_bridge.cpp
  ../modules/fatx/include/fatx.cpp
  ../modules/fatx/fatx_provider.cpp
  ../modules/xdvdfs/xdvdfs.cpp
  ../modules/xdvdfs/xdvdfs_provider.cpp
  kernel_storage_mounts.cpp
)
target_include_directories(kernel_filesystem_provider_smoke PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/.."
  "${CMAKE_CURRENT_SOURCE_DIR}/../modules/fatx/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/../modules/xdvdfs"
)
target_compile_features(kernel_filesystem_provider_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_filesystem_provider_smoke PRIVATE NOMINMAX XBOX_FS_PROVIDER_TEST)
target_compile_options(kernel_filesystem_provider_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_filesystem_provider_smoke COMMAND kernel_filesystem_provider_smoke)

add_executable(kernel_gpu_mmio_guest_smoke
  ../tests/kernel_gpu_mmio_guest_smoke.cpp
  kernel_gpu_mmio.cpp
  kernel_gpu_service.cpp
)
target_include_directories(kernel_gpu_mmio_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_gpu_mmio_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_gpu_mmio_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_gpu_mmio_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_gpu_mmio_guest_smoke COMMAND kernel_gpu_mmio_guest_smoke)


# Exercise the guest-side NV2A RPC client against a deterministic named-pipe peer.
add_executable(kernel_gpu_service_guest_smoke
  ../tests/kernel_gpu_service_guest_smoke.cpp
  kernel_gpu_service.cpp
)
target_include_directories(kernel_gpu_service_guest_smoke PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(kernel_gpu_service_guest_smoke PRIVATE cxx_std_17)
target_compile_definitions(kernel_gpu_service_guest_smoke PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(kernel_gpu_service_guest_smoke PRIVATE /W4 /permissive-)
add_test(NAME kernel_gpu_service_guest_smoke COMMAND kernel_gpu_service_guest_smoke)
