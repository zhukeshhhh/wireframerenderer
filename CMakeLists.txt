cmake_minimum_required(VERSION 3.14)
project(WireframeRenderer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(glad STATIC vendor/glad/src/glad.c)
target_include_directories(glad PUBLIC ${CMAKE_SOURCE_DIR}/vendor/glad/include)

add_subdirectory(vendor/glfw)

find_package(OpenGL REQUIRED)

set(COMMON_INCLUDES
  ${CMAKE_SOURCE_DIR}/src
  ${CMAKE_SOURCE_DIR}/vendor
)

if(EXISTS "${CMAKE_SOURCE_DIR}/src/render_gui.cpp")
  add_executable(render-gui src/render_gui.cpp)
  target_include_directories(render-gui PRIVATE ${COMMON_INCLUDES})
  target_link_libraries(render-gui PRIVATE glad glfw OpenGL::GL)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/src/render_file.cpp")
  add_executable(render-to-file src/render_file.cpp)
  target_include_directories(render-to-file PRIVATE ${COMMON_INCLUDES})
  target_link_libraries(render-to-file PRIVATE glad glfw OpenGL::GL)
endif()
