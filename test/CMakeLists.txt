cmake_minimum_required(VERSION 3.20)
project(rosidlcpp_tests NONE)

find_package(ament_cmake REQUIRED)

if(BUILD_TESTING)
  find_package(ament_cmake_test REQUIRED)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)

  foreach(_check parity interop wchar)
    ament_add_test(${_check}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/${_check}/${_check}.py
        --work ${CMAKE_CURRENT_BINARY_DIR}/${_check}
      ENV PYTHONDONTWRITEBYTECODE=1
      GENERATE_RESULT_FOR_RETURN_CODE_ZERO
      TIMEOUT 900)
  endforeach()
endif()

ament_package()
