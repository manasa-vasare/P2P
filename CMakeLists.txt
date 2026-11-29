# ============================================================================
# Resilient Multi-Peer File Distribution & Recovery Engine - Gate 1
# C++17 / CMake / OpenSSL (SHA-256 only) / std::thread / TCP sockets
#
# Builds natively on Windows 11 (Visual Studio 2022 / MSVC) and on Linux.
#   cmake -S . -B build
#   cmake --build build --config Release
# ============================================================================
cmake_minimum_required(VERSION 3.16)
if(POLICY CMP0091)
  cmake_policy(SET CMP0091 NEW)
endif()
# Use static CRT (/MT in Release, /MTd in Debug) on Windows MSVC so prebuilt
# deploy/bin/*.exe binaries run on fresh Windows PCs without VC++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(resilient_file_engine CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Single-config generators (Makefiles/Ninja) default to Release; multi-config
# generators (Visual Studio) choose with --config.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
  # /utf-8: sources and narrow string literals are UTF-8 (paths are handled
  # as UTF-8 throughout and converted to UTF-16 at the Win32 boundary).
  add_compile_options(/W4 /utf-8 /permissive-)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra)
endif()

if(WIN32)
  # Windows 10 / 11 API level; keep <windows.h> from defining min()/max() or
  # pulling in the legacy winsock.h.
  add_compile_definitions(_WIN32_WINNT=0x0A00 WINVER=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
endif()

if(WIN32 AND NOT OPENSSL_ROOT_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/openssl/include/openssl/evp.h")
  set(OPENSSL_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/openssl")
endif()

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

add_library(engine STATIC
  engine/coding/gf256.cpp
  engine/coding/reed_solomon.cpp
  engine/coding/adaptive_chunker.cpp
  engine/chunking/chunk_manager.cpp
  engine/communication/protocol.cpp
  engine/communication/tcp_client.cpp
  engine/communication/tcp_server.cpp
  engine/dht/dht_id.cpp
  engine/dht/routing_table.cpp
  engine/p2p/p2p_node.cpp
  engine/web/p2p_http_server.cpp
)
target_include_directories(engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(engine PUBLIC OpenSSL::Crypto Threads::Threads)

if(WIN32)
  # ws2_32: sockets; shell32: CommandLineToArgvW; advapi32/crypt32/user32: OpenSSL static; bcrypt: CSPRNG.
  target_link_libraries(engine PUBLIC ws2_32 shell32 advapi32 crypt32 user32 bcrypt)
endif()

add_executable(p2p_node p2p/main.cpp)
target_link_libraries(p2p_node PRIVATE engine)

# ---- Windows: make the OpenSSL DLLs available next to the executable --------
if(WIN32)
  set(_ossl_bin_dirs "")
  if(OPENSSL_ROOT_DIR)
    list(APPEND _ossl_bin_dirs "${OPENSSL_ROOT_DIR}/bin" "${OPENSSL_ROOT_DIR}")
  endif()
  if(OPENSSL_INCLUDE_DIR)
    get_filename_component(_ossl_prefix "${OPENSSL_INCLUDE_DIR}" DIRECTORY)
    list(APPEND _ossl_bin_dirs "${_ossl_prefix}/bin")
  endif()
  set(_ossl_dlls "")
  foreach(_dir IN LISTS _ossl_bin_dirs)
    file(GLOB _found "${_dir}/libcrypto*.dll")
    list(APPEND _ossl_dlls ${_found})
  endforeach()
  list(REMOVE_DUPLICATES _ossl_dlls)
  if(_ossl_dlls)
    add_custom_command(TARGET p2p_node POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_ossl_dlls} $<TARGET_FILE_DIR:p2p_node>
      COMMENT "Copying OpenSSL runtime DLLs next to p2p_node")
  endif()
endif()

# ---- Test: Pure P2P Multi-Node Cluster Verification -------------------------
enable_testing()
add_test(NAME pure_p2p
  COMMAND powershell -ExecutionPolicy Bypass -File ${CMAKE_CURRENT_SOURCE_DIR}/test_pure_p2p.ps1
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

