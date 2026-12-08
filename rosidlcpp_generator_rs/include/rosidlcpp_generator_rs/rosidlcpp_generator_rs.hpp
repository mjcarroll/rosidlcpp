// Copyright 2016-2017 Esteve Fernandez <esteve@apache.org>
// Copyright 2026 Michael Carroll
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#pragma once

#include <rosidlcpp_generator_core/generator_base.hpp>

#include <string>
#include <vector>

class GeneratorRust : public rosidlcpp_core::GeneratorBase {
 public:
  GeneratorRust(rosidlcpp_core::GeneratorArguments generator_arguments, std::string package_version);

  void run();

 private:
  rosidlcpp_core::GeneratorArguments m_arguments;
  std::string m_package_version;
};
