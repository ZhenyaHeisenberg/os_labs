cmake_minimum_required(VERSION 3.15)
project(lab_6_8 C)

set(CMAKE_C_STANDARD 11)

find_package(PkgConfig REQUIRED)
pkg_check_modules(ZMQ REQUIRED libzmq)

add_executable(parent parent.c)
add_executable(child child.c)

target_include_directories(parent PRIVATE ${ZMQ_INCLUDE_DIRS})
target_link_libraries(parent ${ZMQ_LIBRARIES})

target_include_directories(child PRIVATE ${ZMQ_INCLUDE_DIRS})
target_link_libraries(child ${ZMQ_LIBRARIES})