cmake_minimum_required(VERSION 3.20)
project(checker CXX)
set(CMAKE_CXX_STANDARD 20)

find_package(rclcpp REQUIRED)
find_package(rosidl_typesupport_fastrtps_c REQUIRED)
find_package(rosidl_typesupport_fastrtps_cpp REQUIRED)
find_package(stockbase_top_msgs REQUIRED)
find_package(cppbase_top_msgs REQUIRED)

add_executable(checker checker.cpp)
target_link_libraries(checker
  rclcpp::rclcpp
  rosidl_typesupport_fastrtps_c::rosidl_typesupport_fastrtps_c
  rosidl_typesupport_fastrtps_cpp::rosidl_typesupport_fastrtps_cpp
  ${stockbase_top_msgs_TARGETS}
  ${cppbase_top_msgs_TARGETS})
