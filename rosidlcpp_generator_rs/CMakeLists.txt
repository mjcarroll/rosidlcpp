cmake_minimum_required(VERSION 3.12)

project(rosidlcpp_generator_rs)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

set(CMAKE_CXX_STANDARD 23)

find_package(ament_cmake REQUIRED)

find_package(nlohmann_json REQUIRED)
find_package(fmt REQUIRED)

find_package(rosidlcpp_parser REQUIRED)
find_package(rosidlcpp_generator_core REQUIRED)

ament_export_dependencies(ament_cmake)

add_executable(rosidlcpp_generator_rs src/rosidlcpp_generator_rs/rosidlcpp_generator_rs.cpp)

target_include_directories(rosidlcpp_generator_rs PUBLIC include)
target_link_libraries(rosidlcpp_generator_rs PUBLIC fmt::fmt nlohmann_json::nlohmann_json rosidlcpp_parser::rosidlcpp_parser rosidlcpp_generator_core::rosidlcpp_generator_core)

ament_index_register_resource("rosidl_generator_packages")

ament_package(
  CONFIG_EXTRAS "cmake/register_rs.cmake"
    "rosidlcpp_generator_rs-extras.cmake.in"
)

install(
  TARGETS rosidlcpp_generator_rs
  DESTINATION lib/rosidlcpp_generator_rs
)
install(
  DIRECTORY cmake resource
  DESTINATION share/${PROJECT_NAME}
)
