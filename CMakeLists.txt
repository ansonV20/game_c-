cmake_minimum_required(VERSION 3.20)
project(game VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Pull raylib during configure so setup is simple on a fresh machine.
FetchContent_Declare(
  raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 5.5
)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(raylib)

add_executable(game
  src/main.cpp
  src/Game.cpp
  src/Player.cpp
)

target_include_directories(game PRIVATE include)
target_link_libraries(game PRIVATE raylib)

if(MSVC)
  target_compile_options(game PRIVATE /W4 /permissive-)
else()
  target_compile_options(game PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
  target_link_libraries(game PRIVATE winmm)
endif()
