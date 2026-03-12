cmake_minimum_required(VERSION 3.31)
project(raycaster)

set(CMAKE_CXX_STANDARD 20)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/CPM.cmake)

CPMAddPackage("gh:libsdl-org/SDL#release-3.4.2")
CPMAddPackage("gh:libsdl-org/SDL_image#release-3.4.0")
CPMAddPackage("gh:g-truc/glm#1.0.1")

add_executable(raycaster main.cpp)

target_link_libraries(raycaster PRIVATE SDL3::SDL3 SDL3_image::SDL3_image glm::glm)
