cmake_minimum_required(VERSION 3.16)

project(lab1_demo2 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(OpenGL REQUIRED)

find_package(glfw3 3.3 QUIET)
if(NOT glfw3_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GLFW REQUIRED IMPORTED_TARGET glfw3)
endif()

add_executable(demo2 main.c)

if(TARGET glfw)
    target_link_libraries(demo2 PRIVATE glfw OpenGL::GL)
else()
    target_link_libraries(demo2 PRIVATE PkgConfig::GLFW OpenGL::GL)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(demo2 PRIVATE m)
endif()

if(MSVC)
    target_compile_options(demo2 PRIVATE /W4)
else()
    target_compile_options(demo2 PRIVATE -Wall -Wextra -Wpedantic)
endif()
