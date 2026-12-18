# Offscreen editor renderer for the Prism Works suite.
# Builds Core (the shared plugin library from outputs/Source) plus a console
# tool that creates any device's editor offscreen and writes PNG snapshots.
#
#   cmake -S work/visrender -B work/b-vis -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=<JUCE 9.0.4>
#   cmake --build work/b-vis --target visrender
cmake_minimum_required(VERSION 3.22)
project(VisRender LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(PW_SOURCE "${CMAKE_CURRENT_LIST_DIR}/../../outputs/Source" CACHE PATH "Path to outputs/Source")
add_subdirectory("${PW_SOURCE}" pw)
add_executable(visrender main.cpp)
target_link_libraries(visrender PRIVATE Core)
if(MSVC)
  target_compile_options(visrender PRIVATE /bigobj /utf-8)
endif()
add_executable(statetest statetest.cpp)
target_link_libraries(statetest PRIVATE Core)
if(MSVC)
  target_compile_options(statetest PRIVATE /bigobj /utf-8)
endif()
