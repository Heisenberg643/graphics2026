cmake_minimum_required(VERSION 3.16)

project(experiment1 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# glfw3 优先用官方 CMake 配置包；系统若只提供 pkg-config 则自动回退
find_package(glfw3 3.3 QUIET)
if(NOT glfw3_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GLFW REQUIRED IMPORTED_TARGET glfw3)
endif()

# glClear/GL_COLOR_BUFFER_BIT 等符号来自 libGL，需要显式链接
find_package(OpenGL REQUIRED)

add_executable(main main.c)

if(TARGET glfw)
    target_link_libraries(main PRIVATE glfw OpenGL::GL m)
else()
    target_link_libraries(main PRIVATE PkgConfig::GLFW OpenGL::GL m)
endif()

# 便于在 IDE 中调试/跳转
set_target_properties(main PROPERTIES
    C_STANDARD 11
    C_EXTENSIONS OFF
)
