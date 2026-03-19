cmake_minimum_required(VERSION 3.16)
project(Notify)

option(NOTIFY_BUILD_TESTS "Build Notify tests" OFF)

add_library(${PROJECT_NAME} INTERFACE)

target_include_directories(${PROJECT_NAME} INTERFACE "include")
target_compile_features(${PROJECT_NAME} INTERFACE cxx_std_23)

if(NOTIFY_BUILD_TESTS)
  enable_testing()
  
  set(CMAKE_CXX_STANDARD 23)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_EXTENSIONS OFF)

  add_subdirectory("vendor/googletest")

  add_executable(NotifyTests tests/EventDispatcherTests.cpp)

  target_include_directories(NotifyTests PRIVATE 
    "vendor/googletest/googletest/include"
    "include"
  )

  target_link_libraries(NotifyTests PRIVATE gtest_main)

  include(GoogleTest)
  gtest_discover_tests(NotifyTests)
endif()