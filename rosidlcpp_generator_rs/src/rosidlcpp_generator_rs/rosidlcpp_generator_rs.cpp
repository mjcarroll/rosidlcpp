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

#include <rosidlcpp_generator_rs/rosidlcpp_generator_rs.hpp>

#include <rosidlcpp_generator_core/generator_utils.hpp>
#include <rosidlcpp_parser/rosidlcpp_parser.hpp>

#include <argparse/argparse.hpp>

#include <fmt/core.h>
#include <fmt/format.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

using json = nlohmann::json;

enum class Kind {
  Basic,
  String,
  BoundedString,
  Namespaced,
  Array,
  Sequence,
  BoundedSequence,
};

auto kind_of(const json& type) -> Kind {
  if (type.contains("namespaces")) {
    return Kind::Namespaced;
  }
  const auto name = type["name"].get<std::string>();
  if (name == "array") {
    return Kind::Array;
  }
  if (name == "sequence") {
    return type.contains("maximum_size") ? Kind::BoundedSequence : Kind::Sequence;
  }
  if (name == "string" || name == "wstring") {
    return type.contains("maximum_size") ? Kind::BoundedString : Kind::String;
  }
  return Kind::Basic;
}

// Names that are Rust keywords get a trailing underscore.
auto rs_name(const std::string& name) -> std::string {
  static const std::set<std::string_view> keywords = {
      "as", "break", "const", "continue", "crate", "else", "enum", "extern", "false", "fn",
      "for", "if", "impl", "in", "let", "loop", "match", "mod", "move", "mut", "pub", "ref",
      "return", "self", "Self", "static", "struct", "super", "trait", "true", "type", "unsafe",
      "use", "where", "while", "gen", "async", "await", "dyn", "abstract", "become", "box",
      "do", "final", "macro", "override", "priv", "typeof", "unsized", "virtual", "yield",
      "try"};
  return keywords.contains(name) ? name + "_" : name;
}

// current_idiomatic: the module being generated; desired_idiomatic: the type wanted.
auto rs_type(const json& type, const std::string& package_name, bool current_idiomatic, bool desired_idiomatic) -> std::string {
  const bool idiomatic = current_idiomatic && desired_idiomatic;
  const auto name = type["name"].get<std::string>();
  switch (kind_of(type)) {
    case Kind::Array:
      return fmt::format("[{}; {}]", rs_type(type["value_type"], package_name, current_idiomatic, desired_idiomatic), type["size"].get<size_t>());
    case Kind::Sequence:
      return fmt::format("{}<{}>", idiomatic ? "Vec" : "rosidl_runtime_rs::Sequence", rs_type(type["value_type"], package_name, current_idiomatic, desired_idiomatic));
    case Kind::BoundedSequence:
      // SequenceAlloc is not implemented for idiomatic types.
      return fmt::format("rosidl_runtime_rs::BoundedSequence<{}, {}>", rs_type(type["value_type"], package_name, current_idiomatic, false), type["maximum_size"].get<size_t>());
    case Kind::String:
      if (idiomatic) {
        return "std::string::String";
      }
      return name == "string" ? "rosidl_runtime_rs::String" : "rosidl_runtime_rs::WString";
    case Kind::BoundedString:
      return fmt::format("rosidl_runtime_rs::{}<{}>", name == "string" ? "BoundedString" : "BoundedWString", type["maximum_size"].get<size_t>());
    case Kind::Namespaced: {
      auto parts = type["namespaces"].get<std::vector<std::string>>();
      parts.push_back(name);
      if (parts.front() == package_name) {
        parts.erase(parts.begin());
        parts.insert(parts.begin(), current_idiomatic ? "super" : "super::super");
      }
      if (!desired_idiomatic && std::find(parts.begin(), parts.end() - 1, "rmw") == parts.end() - 1) {
        parts.insert(parts.end() - 1, "rmw");
      }
      return fmt::format("{}", fmt::join(parts, "::"));
    }
    case Kind::Basic:
      break;
  }
  static const std::unordered_map<std::string, std::string> basic = {
      {"boolean", "bool"}, {"byte", "u8"}, {"octet", "u8"}, {"char", "u8"}, {"wchar", "u16"},
      {"float", "f32"}, {"double", "f64"}, {"int8", "i8"}, {"uint8", "u8"}, {"int16", "i16"},
      {"uint16", "u16"}, {"int32", "i32"}, {"uint32", "u32"}, {"int64", "i64"}, {"uint64", "u64"}};
  const auto it = basic.find(name);
  if (it == basic.end()) {
    throw std::runtime_error("unknown type '" + name + "'");
  }
  return it->second;
}

auto constant_value(const json& value) -> std::string {
  if (value.is_boolean()) {
    return value.get<bool>() ? "true" : "false";
  }
  return value.is_string() ? value.get<std::string>() : value.dump();
}

auto string_constant_value(const std::string& value) -> std::string {
  std::string result;
  for (const char c : value) {
    if (c == '\\' || c == '\'') {
      result += '\\';
    }
    result += c;
  }
  return "\"" + result + "\"";
}

// Conversion of one field between the idiomatic and the RMW message.
struct Conversions {
  std::string owned;
  std::string borrowed;
  std::string from_rmw;
};

auto conversions(const json& type, const std::string& name, const std::string& package_name) -> Conversions {
  const auto field = "msg." + name;
  const auto kind = kind_of(type);
  const bool nested = kind == Kind::Array || kind == Kind::Sequence;
  const auto& element = nested ? type["value_type"] : type;
  const auto element_kind = kind_of(element);
  const auto element_type = element_kind == Kind::Namespaced ? rs_type(element, package_name, true, true) : "";

  const auto into = [&](std::string_view cow, const std::string& value) {
    return fmt::format("{}::into_rmw_message(std::borrow::Cow::{}({})).into_owned()", element_type, cow, value);
  };
  const std::string to_ros_string = "elem.as_str().into()";

  if (kind == Kind::Array) {
    if (element_kind == Kind::String) {
      return {field + ".map(|elem| " + to_ros_string + ")",
              field + ".iter().map(|elem| " + to_ros_string + ").collect::<Vec<_>>().try_into().unwrap()",
              field + ".map(|elem| elem.to_string())"};
    }
    if (element_kind == Kind::Namespaced) {
      return {field + ".map(|elem| " + into("Owned", "elem") + ")",
              field + ".iter().map(|elem| " + into("Borrowed", "elem") + ").collect::<Vec<_>>().try_into().unwrap()",
              field + ".map(" + element_type + "::from_rmw_message)"};
    }
    const auto copy = element_kind == Kind::Basic ? field : field + ".clone()";
    return {copy, copy, field};
  }
  if (kind == Kind::Sequence) {
    if (element_kind == Kind::String) {
      return {field + ".into_iter().map(|elem| " + to_ros_string + ").collect()",
              field + ".iter().map(|elem| " + to_ros_string + ").collect()",
              field + ".into_iter().map(|elem| elem.to_string()).collect()"};
    }
    if (element_kind == Kind::Namespaced) {
      return {field + ".into_iter().map(|elem| " + into("Owned", "elem") + ").collect()",
              field + ".iter().map(|elem| " + into("Borrowed", "elem") + ").collect()",
              field + ".into_iter().map(" + element_type + "::from_rmw_message).collect()"};
    }
    return {field + ".as_slice().into()", field + ".as_slice().into()",
            field + (element_kind == Kind::Basic ? ".into()" : ".into_iter().collect()")};
  }
  if (kind == Kind::String) {
    return {field + ".as_str().into()", field + ".as_str().into()", field + ".to_string()"};
  }
  if (kind == Kind::Namespaced) {
    return {into("Owned", field), into("Borrowed", "&" + field), element_type + "::from_rmw_message(" + field + ")"};
  }
  return {field, kind == Kind::Basic ? field : field + ".clone()", field};
}

auto comments_of(const json& element) -> json {
  return element.value("comments", json::array());
}

// Everything the templates need to know about one message.
auto describe_message(const json& message, const std::string& package_name) -> json {
  const auto name = message["type"]["name"].get<std::string>();
  json result = {
      {"name", name},
      {"namespace", message["type"]["namespaces"].back()},
      {"comments", comments_of(message)},
      {"non_camel_case", name.find('_', 1) != std::string::npos},
      {"constants", json::array()},
      {"members", json::array()}};

  for (const auto& constant : message.value("constants", json::array())) {
    const auto& type = constant["type"];
    const bool is_string = kind_of(type) == Kind::String || kind_of(type) == Kind::BoundedString;
    result["constants"].push_back({
        {"name", rs_name(constant["name"].get<std::string>())},
        {"comments", comments_of(constant)},
        {"type", is_string ? "&'static str" : rs_type(type, package_name, true, true)},
        {"value", is_string ? string_constant_value(constant["value"].get<std::string>()) : constant_value(constant["value"])}});
  }

  for (const auto& member : message.value("members", json::array())) {
    const auto& type = member["type"];
    const auto field = rs_name(member["name"].get<std::string>());
    const auto converted = conversions(type, field, package_name);
    result["members"].push_back({
        {"name", field},
        {"comments", comments_of(member)},
        // serde only derives arrays of up to 32 elements by itself.
        {"big_array", kind_of(type) == Kind::Array && type["size"].get<size_t>() > 32},
        {"idiomatic_type", rs_type(type, package_name, true, true)},
        {"rmw_type", rs_type(type, package_name, false, false)},
        {"owned", converted.owned},
        {"borrowed", converted.borrowed},
        {"from_rmw", converted.from_rmw}});
  }
  return result;
}

// All interfaces of one namespace (msg, srv or action), in the order they are emitted.
struct Namespace {
  std::string kind;
  json messages = json::array();
  json services = json::array();
  json actions = json::array();
};

// Stock rosidl_parser drops the comment above a service or action section.
auto describe_part(const json& message, const std::string& package_name) -> json {
  auto result = describe_message(message, package_name);
  result["comments"] = json::array();
  return result;
}

class Collector {
 public:
  explicit Collector(std::string package_name) : m_package_name(std::move(package_name)) {}

  void add_message(const json& message) {
    entry(message["type"], "msg").messages.push_back(describe_message(message, m_package_name));
  }

  void add_service(const json& service) {
    add_service_to(entry(service["type"], "srv"), service);
  }

  void add_action(const json& action) {
    auto& target = entry(action["type"], "action");
    for (const auto* part : {"goal", "result", "feedback", "feedback_message"}) {
      target.messages.push_back(describe_part(action[part], m_package_name));
    }
    // The wrapper services come after all of the action's own messages.
    m_action_services.emplace_back(&target, action["send_goal_service"]);
    m_action_services.emplace_back(&target, action["get_result_service"]);
    target.actions.push_back({{"name", action["type"]["name"]}, {"namespace", action["type"]["namespaces"].back()}});
  }

  auto take() -> const std::map<std::string, Namespace>& {
    for (const auto& [target, service] : m_action_services) {
      add_service_to(*target, service);
    }
    m_action_services.clear();
    return m_namespaces;
  }

 private:
  void add_service_to(Namespace& target, const json& service) {
    target.messages.push_back(describe_part(service["request_message"], m_package_name));
    target.messages.push_back(describe_part(service["response_message"], m_package_name));
    target.services.push_back({{"name", service["type"]["name"]}, {"namespace", service["type"]["namespaces"].back()}});
  }

  auto entry(const json& type, const std::string& kind) -> Namespace& {
    const auto namespaces = type["namespaces"].get<std::vector<std::string>>();
    if (namespaces.size() != 2 || namespaces[0] != m_package_name) {
      throw std::runtime_error(fmt::format("Expected namespace '{}::<name>', got '{}'", m_package_name, fmt::join(namespaces, "::")));
    }
    if (rs_name(namespaces[1]) != namespaces[1]) {
      throw std::runtime_error("Namespace '" + namespaces[1] + "' cannot be emitted as a Rust module name");
    }
    auto& result = m_namespaces[namespaces[1]];
    if (!result.kind.empty() && result.kind != kind) {
      throw std::runtime_error("Namespace '" + namespaces[1] + "' contains multiple top-level kinds");
    }
    result.kind = kind;
    return result;
  }

  std::string m_package_name;
  std::map<std::string, Namespace> m_namespaces;
  std::vector<std::pair<Namespace*, json>> m_action_services;
};

}  // namespace

GeneratorRust::GeneratorRust(rosidlcpp_core::GeneratorArguments generator_arguments, std::string package_version)
    : GeneratorBase(), m_arguments(std::move(generator_arguments)), m_package_version(std::move(package_version)) {
  set_input_path(m_arguments.template_dir + "/");
  set_output_path(m_arguments.output_dir + "/");
}

void GeneratorRust::run() {
  auto template_idiomatic = parse_template("./idiomatic.rs.template");
  auto template_rmw = parse_template("./rmw.rs.template");
  auto template_lib = parse_template("./lib.rs.template");
  auto template_cargo = parse_template("./Cargo.toml.template");

  Collector collector(m_arguments.package_name);
  for (const auto& [path, file_path] : m_arguments.idl_tuples) {
    const auto idl_json = rosidlcpp_parser::parse_idl_file(path + "/" + file_path);
    const auto ros_json = rosidlcpp_parser::convert_idljson_to_rosjson(idl_json, file_path);
    for (const auto& message : ros_json.value("messages", json::array())) {
      collector.add_message(message["message"]);
    }
    for (const auto& service : ros_json.value("services", json::array())) {
      collector.add_service(service);
    }
    for (const auto& action : ros_json.value("actions", json::array())) {
      collector.add_action(action);
    }
  }

  const auto source_dir = m_arguments.output_dir + "/rust/src";
  std::filesystem::create_directories(source_dir);

  json lib = {{"namespaces", json::array()}};
  for (const auto& [name, content] : collector.take()) {
    std::filesystem::create_directories(source_dir + "/" + name);
    const json data = {
        {"package_name", m_arguments.package_name},
        {"messages", content.messages},
        {"services", content.services},
        {"actions", content.actions}};
    write_template(template_idiomatic, data, fmt::format("rust/src/{}.rs", name), false);
    write_template(template_rmw, data, fmt::format("rust/src/{}/rmw.rs", name), false);
    lib["namespaces"].push_back(name);
  }
  write_template(template_lib, lib, "rust/src/lib.rs", false);

  std::set<std::string> dependencies;
  for (const auto& dependency : m_arguments.ros_interface_dependencies) {
    const auto package = dependency.substr(0, dependency.find(':'));
    if (package != m_arguments.package_name) {
      dependencies.insert(package);
    }
  }
  const json cargo = {
      {"package_name", m_arguments.package_name},
      {"package_version", m_package_version},
      {"dependencies", dependencies}};
  write_template(template_cargo, cargo, "rust/Cargo.toml", false);

  std::ofstream(m_arguments.output_dir + "/rust/build.rs") << "fn main() {\n}\n";
}

auto main(int argc, char** argv) -> int {
  argparse::ArgumentParser argument_parser("rosidlcpp_generator_rs");
  argument_parser.add_argument("--generator-arguments-file").required().help("The location of the file containing the generator arguments");
  argument_parser.add_argument("--typesupport-impls").default_value(std::string{}).help("Accepted for compatibility with rosidl_generator_rs");

  try {
    argument_parser.parse_args(argc, argv);
    const auto arguments_file = argument_parser.get<std::string>("--generator-arguments-file");
    std::ifstream stream(arguments_file);
    const auto package_version = nlohmann::json::parse(stream).value("package_version", "0.0.0");
    GeneratorRust generator(rosidlcpp_core::parse_arguments(arguments_file), package_version);
    generator.run();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
