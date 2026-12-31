cmake_minimum_required(VERSION 3.20)
project(Halle33790 VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(raylib)

add_executable(Halle33790 src/main.cpp)
target_link_libraries(Halle33790 PRIVATE raylib)

if(MSVC)
    target_compile_options(Halle33790 PRIVATE /W4 /permissive-)
else()
    target_compile_options(Halle33790 PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_link_libraries(Halle33790 PRIVATE winmm)
endif()
