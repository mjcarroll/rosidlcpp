cmake_minimum_required(VERSION 3.20)
project(checker CXX)
set(CMAKE_CXX_STANDARD 20)

find_package(rosidl_typesupport_fastrtps_cpp REQUIRED)
find_package(wide_msgs REQUIRED)

add_executable(checker checker.cpp)
target_link_libraries(checker
  rosidl_typesupport_fastrtps_cpp::rosidl_typesupport_fastrtps_cpp
  ${wide_msgs_TARGETS}
  fastcdr)
