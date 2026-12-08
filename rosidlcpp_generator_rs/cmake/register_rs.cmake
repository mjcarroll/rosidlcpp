# Copyright 2016-2017 Esteve Fernandez <esteve@apache.org>
# Copyright 2026 Michael Carroll
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

macro(rosidlcpp_generator_rs_extras BIN TEMPLATE_DIR)
  if(NOT USE_ROSIDL_GENERATORS)
    find_package(ament_cmake_core QUIET REQUIRED)
    find_package(rosidl_typesupport_c QUIET REQUIRED)

    # Replace rosidl_generator_rs, if it is installed, with this generator.
    find_package(rosidl_generator_rs QUIET)
    list(
      TRANSFORM AMENT_EXTENSIONS_rosidl_generate_idl_interfaces
      REPLACE "rosidl_generator_rs:rosidl_generator_rs_generate_interfaces.cmake"
      "rosidlcpp_generator_rs:rosidlcpp_generator_rs_generate_interfaces.cmake"
    )

    normalize_path(BIN "${BIN}")
    set(rosidlcpp_generator_rs_BIN "${BIN}")

    normalize_path(TEMPLATE_DIR "${TEMPLATE_DIR}")
    set(rosidlcpp_generator_rs_TEMPLATE_DIR "${TEMPLATE_DIR}")
  endif()
endmacro()
