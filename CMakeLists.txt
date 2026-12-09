cmake_minimum_required(VERSION 3.16)
project(semester_planner LANGUAGES CXX)

add_executable(semester_planner main.cpp Planner.cpp Storage.cpp)
target_compile_features(semester_planner PRIVATE cxx_std_20)
set_target_properties(semester_planner PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
    target_compile_options(semester_planner PRIVATE /W4 /utf-8)
else()
    target_compile_options(semester_planner PRIVATE -Wall -Wextra -Wpedantic)
endif()
