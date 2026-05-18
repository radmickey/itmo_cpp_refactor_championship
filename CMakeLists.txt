cmake_minimum_required(VERSION 3.20)
project(itmo_search LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Минимальные компиляторы: GCC 11 / Clang 14 (полный C++20: std::span, concepts, ranges).
# Для -fsanitize=thread желательно GCC 12+ / Clang 14+.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 11)
    message(FATAL_ERROR "GCC >= 11 required, got ${CMAKE_CXX_COMPILER_VERSION}")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 14)
    message(FATAL_ERROR "Clang >= 14 required, got ${CMAKE_CXX_COMPILER_VERSION}")
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# -----------------------------------------------------------------------------
# Warnings
# -----------------------------------------------------------------------------
add_library(itmo_search_warnings INTERFACE)
target_compile_options(itmo_search_warnings INTERFACE
    -Wall -Wextra -Wpedantic
)

# -----------------------------------------------------------------------------
# Optional ThreadSanitizer profile: cmake -DITMO_SEARCH_TSAN=ON ...
# -----------------------------------------------------------------------------
option(ITMO_SEARCH_TSAN "Build with ThreadSanitizer" OFF)
if(ITMO_SEARCH_TSAN)
    message(STATUS "ThreadSanitizer enabled")
    add_compile_options(-fsanitize=thread -g -O1 -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()

# -----------------------------------------------------------------------------
# Dependencies via FetchContent
# -----------------------------------------------------------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# cpp-httplib (header-only HTTP server)
FetchContent_Declare(
    httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG        v0.15.3
)
FetchContent_MakeAvailable(httplib)

# nlohmann/json
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
)
FetchContent_MakeAvailable(nlohmann_json)

# GoogleTest
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.14.0
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Google Benchmark
FetchContent_Declare(
    benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG        v1.8.3
)
set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(benchmark)

# -----------------------------------------------------------------------------
# search_lib — все поисковые сущности
# -----------------------------------------------------------------------------
add_library(search_lib STATIC
    src/document.cpp
    src/index.cpp
    src/tokenizer.cpp
)
target_include_directories(search_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(search_lib
    PUBLIC  itmo_search_warnings
)

# -----------------------------------------------------------------------------
# search_service — HTTP-сервер
# -----------------------------------------------------------------------------
add_executable(search_service app/main.cpp)
target_link_libraries(search_service
    PRIVATE search_lib
            httplib::httplib
            nlohmann_json::nlohmann_json
            itmo_search_warnings
)

# -----------------------------------------------------------------------------
# search_tests — GoogleTest
# -----------------------------------------------------------------------------
enable_testing()
add_executable(search_tests
    tests/test_index.cpp
    tests/test_tokenizer.cpp
)
target_link_libraries(search_tests
    PRIVATE search_lib
            GTest::gtest_main
            itmo_search_warnings
)
include(GoogleTest)
gtest_discover_tests(search_tests)

# -----------------------------------------------------------------------------
# search_bench — Google Benchmark
# -----------------------------------------------------------------------------
add_executable(search_bench bench/bench_index.cpp)
target_link_libraries(search_bench
    PRIVATE search_lib
            benchmark::benchmark
            benchmark::benchmark_main
            nlohmann_json::nlohmann_json
            itmo_search_warnings
)
# Default dataset path: <repo>/data/ads.jsonl. Override at runtime via
# ITMO_SEARCH_DATA env var.
target_compile_definitions(search_bench PRIVATE
    ITMO_SEARCH_DEFAULT_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data/ads.jsonl"
    ITMO_SEARCH_DEFAULT_TOKENS="${CMAKE_CURRENT_SOURCE_DIR}/data/tokens.json"
)
