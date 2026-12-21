cmake_minimum_required(VERSION 3.16)
project(wavebench LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(ENABLE_TSAN "Build with ThreadSanitizer" OFF)
option(WAVEBENCH_BUILD_TESTS "Build unit tests" ON)

if(ENABLE_SANITIZERS AND ENABLE_TSAN)
  message(FATAL_ERROR "ENABLE_SANITIZERS and ENABLE_TSAN cannot be enabled together")
endif()

if(ENABLE_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(ENABLE_TSAN)
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
endif()

add_library(wavebench
  src/bench.cpp
  src/config.cpp
  src/frame.cpp
  src/numeric.cpp
)
target_include_directories(wavebench PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(wavebench PRIVATE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow
  -ffp-contract=off -fno-fast-math
)

if(WAVEBENCH_BUILD_TESTS)
  enable_testing()
  add_executable(unit_tests
    tests/main.cpp
    tests/oracle.cpp
    tests/test_config.cpp
    tests/test_numeric.cpp
    tests/test_physics.cpp
    tests/test_threads.cpp
    tests/test_frames.cpp
    tests/test_stress.cpp
  )
  target_include_directories(unit_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest
    ${CMAKE_CURRENT_SOURCE_DIR}/tests
  )
  target_link_libraries(unit_tests PRIVATE wavebench)
  target_compile_options(unit_tests PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow
    -ffp-contract=off -fno-fast-math
  )
  add_test(NAME unit_tests COMMAND unit_tests)
endif()
