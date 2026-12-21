cmake_minimum_required(VERSION 3.16)
project(jilog LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(JILOG_BUILD_TESTS "Build unit tests" ON)

if(ENABLE_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(jilog
  src/error.cpp
  src/node.cpp
  src/reader.cpp
  src/writer.cpp
)
target_include_directories(jilog PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(jilog PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

if(JILOG_BUILD_TESTS)
  enable_testing()
  add_executable(unit_tests
    tests/main.cpp
    tests/test_node.cpp
    tests/test_reader.cpp
    tests/test_writer.cpp
    tests/test_golden.cpp
    tests/test_control.cpp
    tests/test_reference.cpp
    tests/test_fuzz.cpp
  )
  target_include_directories(unit_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest
  )
  target_link_libraries(unit_tests PRIVATE jilog)
  target_compile_options(unit_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME unit_tests COMMAND unit_tests)
endif()
