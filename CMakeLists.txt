cmake_minimum_required(VERSION 3.20)
project(matching_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(ME_ENABLE_ASAN "Build with AddressSanitizer + UBSan" ON)

# ---- Common warnings / sanitizers -------------------------------------------
add_library(me_options INTERFACE)
target_compile_options(me_options INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
if(ME_ENABLE_ASAN)
  target_compile_options(me_options INTERFACE
    -fsanitize=address,undefined -fno-omit-frame-pointer -g)
  target_link_options(me_options INTERFACE -fsanitize=address,undefined)
endif()

# ---- Core library -----------------------------------------------------------
file(GLOB_RECURSE ME_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/src/*.cpp)
if(ME_SOURCES)
  add_library(matching_engine STATIC ${ME_SOURCES})
  target_include_directories(matching_engine PUBLIC ${PROJECT_SOURCE_DIR}/include)
  target_link_libraries(matching_engine PRIVATE me_options)
else()
  # Header-only until the first .cpp lands in src/
  add_library(matching_engine INTERFACE)
  target_include_directories(matching_engine INTERFACE ${PROJECT_SOURCE_DIR}/include)
endif()

# ---- Trade store (SQLite) ---------------------------------------------------
# Kept separate from matching_engine so the engine does not depend on SQLite.
find_package(SQLite3 REQUIRED)
add_library(trade_store STATIC store/trade_store.cpp)
target_include_directories(trade_store PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(trade_store PUBLIC SQLite::SQLite3 PRIVATE me_options)

# ---- Network layer ----------------------------------------------------------
# Kept separate so OrderBook and TradeStore do not know the network exists.
add_library(me_net STATIC net/protocol.cpp net/socket.cpp net/server.cpp net/line_buffer.cpp
  net/order_handler.cpp)
target_include_directories(me_net PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(me_net PUBLIC matching_engine trade_store PRIVATE me_options)

add_executable(me_server app/server_main.cpp)
target_link_libraries(me_server PRIVATE me_net me_options)

# ---- Tests ------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  file(GLOB_RECURSE ME_TEST_SOURCES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/tests/*.cpp)
  add_executable(me_tests ${ME_TEST_SOURCES})
  target_link_libraries(me_tests PRIVATE matching_engine trade_store me_net me_options GTest::gtest_main)

  include(GoogleTest)
  gtest_discover_tests(me_tests)
endif()


add_executable(me_bench bench/bench.cpp)
target_link_libraries(me_bench PRIVATE matching_engine me_options)

add_executable(me_store_bench bench/store_bench.cpp)
target_link_libraries(me_store_bench PRIVATE trade_store me_options)

add_executable(me_net_bench bench/net_bench.cpp)
target_link_libraries(me_net_bench PRIVATE me_net me_options)
