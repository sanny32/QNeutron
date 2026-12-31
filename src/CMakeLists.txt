cmake_minimum_required(VERSION 3.21)
project(QNeutron VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(QNEUTRON_BUILD_TESTS "Build QNeutron tests" OFF)

include(cmake/qt.cmake)
include(cmake/dependencies.cmake)

add_subdirectory(core)
add_subdirectory(ui)
add_subdirectory(app)
if(QNEUTRON_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
