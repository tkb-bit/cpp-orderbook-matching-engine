cmake_minimum_required(VERSION 3.16)
project(cpp_orderbook_matching_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(orderbook_server src/main.cpp)
target_include_directories(orderbook_server PRIVATE include)
if(WIN32)
    target_link_libraries(orderbook_server PRIVATE ws2_32)
endif()

enable_testing()
add_executable(orderbook_tests tests/orderbook_test.cpp)
target_include_directories(orderbook_tests PRIVATE include)
add_test(NAME OrderBookUnitTests COMMAND orderbook_tests)
