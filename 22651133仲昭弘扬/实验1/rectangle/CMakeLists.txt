cmake_minimum_required(VERSION 3.20)
project(rectangle LANGUAGES C)

set(GLFW_ROOT "" CACHE PATH "Directory containing the GLFW headers and libraries")
find_path(GLFW_INCLUDE_DIR GLFW/glfw3.h HINTS "${GLFW_ROOT}/include" REQUIRED)
find_library(GLFW_LIBRARY glfw3 HINTS "${GLFW_ROOT}/lib-mingw-w64" REQUIRED)
find_package(OpenGL REQUIRED)

add_executable(rectangle main.c)
target_include_directories(rectangle PRIVATE "${GLFW_INCLUDE_DIR}")
target_link_libraries(rectangle PRIVATE "${GLFW_LIBRARY}" OpenGL::GL gdi32)
