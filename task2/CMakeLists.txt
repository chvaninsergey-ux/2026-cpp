cmake_minimum_required(VERSION 3.16)
project(lablog VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_SANITIZERS "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(ENABLE_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(lablog STATIC
  src/crc32.cpp
  src/error.cpp
  src/format.cpp
  src/journal.cpp
  src/logger.cpp
  src/posix.cpp
)
target_include_directories(lablog PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(lablog PRIVATE -Wall -Wextra -Wpedantic -Wshadow)

include(CTest)
if(BUILD_TESTING)
  add_executable(unit_tests
    tests/main.cpp
    tests/test_basic.cpp
    tests/test_format.cpp
    tests/test_recovery.cpp
    tests/test_eviction.cpp
    tests/test_errors.cpp
    tests/test_oracle.cpp
    tests/test_crash.cpp
  )
  target_link_libraries(unit_tests PRIVATE lablog)
  target_include_directories(unit_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
    ${CMAKE_CURRENT_SOURCE_DIR}/tests
  )
  target_compile_options(unit_tests PRIVATE -Wall -Wextra)
  add_test(NAME unit_tests COMMAND unit_tests)
endif()
