cmake_minimum_required(VERSION 3.20)

project(fizzbuzz_cpp VERSION 1.0.0 LANGUAGES CXX)

option(BUILD_TESTING "Build the test suite" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(fizzbuzz_core
    src/application.cpp
    src/http.cpp
    src/repository.cpp
    src/service.cpp
    src/util.cpp
)

target_include_directories(fizzbuzz_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(WIN32)
    target_link_libraries(fizzbuzz_core PUBLIC ws2_32)
endif()

add_executable(fizzbuzz_server
    src/main.cpp
)

target_link_libraries(fizzbuzz_server PRIVATE fizzbuzz_core)

if(BUILD_TESTING)
    enable_testing()

    add_executable(fizzbuzz_tests
        tests/test_shortener.cpp
    )

    target_link_libraries(fizzbuzz_tests PRIVATE fizzbuzz_core)

    add_test(NAME fizzbuzz_tests COMMAND fizzbuzz_tests)
endif()