cmake_minimum_required(VERSION 3.16)
project(OrderBookSimulator VERSION 1.0.0 LANGUAGES CXX)

add_executable(OrderBookSimulator
    src/main.cpp
    src/OrderBook.cpp
    src/EventManager.cpp
)

target_include_directories(OrderBookSimulator PRIVATE src)
target_compile_features(OrderBookSimulator PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(OrderBookSimulator PRIVATE /W4)
else()
    target_compile_options(OrderBookSimulator PRIVATE -Wall -Wextra -Wpedantic -pthread)
    target_link_options(OrderBookSimulator PRIVATE -pthread)
endif()

enable_testing()

add_executable(OrderBookTests
    tests/OrderBookTests.cpp
    src/OrderBook.cpp
)

target_include_directories(OrderBookTests PRIVATE src tests)
target_compile_features(OrderBookTests PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(OrderBookTests PRIVATE /W4)
else()
    target_compile_options(OrderBookTests PRIVATE -Wall -Wextra -Wpedantic -pthread)
    target_link_options(OrderBookTests PRIVATE -pthread)
endif()

add_test(NAME OrderBookTests COMMAND OrderBookTests)
