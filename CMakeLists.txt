cmake_minimum_required(VERSION 3.15)
project(btc-cw-core
    VERSION   0.1.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---------------------------------------------------------------------------
# secp256k1 — pulled in as a git submodule under extern/secp256k1
# ---------------------------------------------------------------------------
set(SECP256K1_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/secp256k1")

if(NOT EXISTS "${SECP256K1_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR
        "secp256k1 source not found at ${SECP256K1_SOURCE_DIR}.\n"
        "Run:  git submodule add https://github.com/bitcoin-core/secp256k1.git extern/secp256k1\n"
        "      git submodule update --init --recursive"
    )
endif()

# Build secp256k1 as a static library with only what we need.
set(SECP256K1_ENABLE_MODULE_RECOVERY OFF CACHE BOOL "" FORCE)
set(SECP256K1_ENABLE_MODULE_SCHNORRSIG OFF CACHE BOOL "" FORCE)
set(SECP256K1_ENABLE_MODULE_MUSIG OFF CACHE BOOL "" FORCE)
set(SECP256K1_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SECP256K1_BUILD_EXHAUSTIVE_TESTS OFF CACHE BOOL "" FORCE)
set(SECP256K1_BUILD_BENCHMARK OFF CACHE BOOL "" FORCE)
set(SECP256K1_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

add_subdirectory("${SECP256K1_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/secp256k1" EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# btc-cw-core static library
# ---------------------------------------------------------------------------
add_library(btccw_core STATIC
    src/base43.cpp
    src/checksum.cpp
    src/morse.cpp
    src/transaction.cpp
)

target_include_directories(btccw_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(btccw_core
    PRIVATE secp256k1
)

# Expose secp256k1 headers to our translation units (but not downstream).
target_include_directories(btccw_core
    PRIVATE "${SECP256K1_SOURCE_DIR}/include"
)

# ---------------------------------------------------------------------------
# Tests (optional, build with -DBTCCW_BUILD_TESTS=ON)
# ---------------------------------------------------------------------------
option(BTCCW_BUILD_TESTS "Build btc-cw-core unit tests" OFF)

if(BTCCW_BUILD_TESTS)
    enable_testing()
    add_executable(btccw_tests tests/test_main.cpp)
    target_link_libraries(btccw_tests PRIVATE btccw_core secp256k1)
    target_include_directories(btccw_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${SECP256K1_SOURCE_DIR}/include"
    )
    add_test(NAME btccw_tests COMMAND btccw_tests)
endif()
