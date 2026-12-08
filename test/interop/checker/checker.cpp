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

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "cppbase_top_msgs/msg/top.h"
#include "cppbase_top_msgs/msg/top.hpp"
#include "fastcdr/Cdr.h"
#include "rclcpp/rclcpp.hpp"
#include "rclcpp/serialization.hpp"
#include "rosidl_typesupport_cpp/message_type_support.hpp"
#include "rosidl_typesupport_fastrtps_c/identifier.h"
#include "rosidl_typesupport_fastrtps_cpp/buffer_serialization.hpp"
#include "rosidl_typesupport_fastrtps_cpp/identifier.hpp"
#include "rosidl_typesupport_fastrtps_cpp/message_type_support.h"
#include "stockbase_top_msgs/msg/top.h"
#include "stockbase_top_msgs/msg/top.hpp"

template<typename Top>
Top make_message()
{
  Top message;
  message.blob.data = std::vector<uint8_t>{1, 2, 3, 4, 5};
  message.blob.bounded.push_back(6);
  message.blob.fixed = {7, 8};
  message.blob.label = "blob";
  message.blobs.resize(2);
  message.blobs[1].data = std::vector<uint8_t>(1000, 9);
  message.raw = std::vector<uint8_t>(70000, 10);
  message.big = 18446744073709551615u;
  return message;
}

// The middleware only uses the endpoint aware callbacks when it negotiates a
// buffer backend, so call them directly.  This covers the CPU path only.
void check_endpoint_callbacks(
  const rosidl_message_type_support_t * type_support, const char * identifier,
  const void * sent, void * received, const std::string & name)
{
  const auto * handle = get_message_typesupport_handle(type_support, identifier);
  if (!handle) {
    throw std::runtime_error(name + ": no fastrtps type support");
  }
  const auto * callbacks = static_cast<const message_type_support_callbacks_t *>(handle->data);
  if (!callbacks->has_buffer_fields) {
    throw std::runtime_error(name + ": has_buffer_fields is false");
  }

  std::vector<char> storage(1u << 20);
  eprosima::fastcdr::FastBuffer buffer(storage.data(), storage.size());
  eprosima::fastcdr::Cdr cdr(buffer);
  const rmw_topic_endpoint_info_t endpoint{};
  const rosidl_typesupport_fastrtps_cpp::BufferSerializationContext context{};
  if (!callbacks->cdr_serialize_with_endpoint(sent, cdr, endpoint, context)) {
    throw std::runtime_error(name + ": endpoint serialization failed");
  }
  cdr.reset();
  if (!callbacks->cdr_deserialize_with_endpoint(cdr, received, endpoint, context)) {
    throw std::runtime_error(name + ": endpoint deserialization failed");
  }
}

template<typename Top>
std::vector<uint8_t> check(const std::string & name)
{
  const Top sent = make_message<Top>();

  rclcpp::Serialization<Top> serialization;
  // CDR leaves alignment padding untouched, so start from a zeroed buffer.
  rclcpp::SerializedMessage serialized(1u << 20);
  std::memset(serialized.get_rcl_serialized_message().buffer, 0, serialized.capacity());
  serialization.serialize_message(&sent, &serialized);
  Top received;
  serialization.deserialize_message(&serialized, &received);
  if (!(sent == received)) {
    throw std::runtime_error(name + ": serialization round trip changed the message");
  }

  Top from_endpoint;
  check_endpoint_callbacks(
    rosidl_typesupport_cpp::get_message_type_support_handle<Top>(),
    rosidl_typesupport_fastrtps_cpp::typesupport_identifier, &sent, &from_endpoint, name);
  if (!(sent == from_endpoint)) {
    throw std::runtime_error(name + ": endpoint round trip changed the message");
  }

  auto node = std::make_shared<rclcpp::Node>("checker_" + name);
  std::shared_ptr<const Top> echoed;
  auto subscription = node->template create_subscription<Top>(
    name, 1, [&echoed](std::shared_ptr<const Top> message) {echoed = message;});
  auto publisher = node->template create_publisher<Top>(name, 1);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (!echoed && std::chrono::steady_clock::now() < deadline) {
    publisher->publish(sent);
    rclcpp::spin_some(node);
    rclcpp::sleep_for(std::chrono::milliseconds(50));
  }
  if (!echoed) {
    throw std::runtime_error(name + ": nothing received");
  }
  if (!(sent == *echoed)) {
    throw std::runtime_error(name + ": published message differs");
  }

  std::printf("C++ %s: serialize and publish ok\n", name.c_str());
  const auto & raw = serialized.get_rcl_serialized_message();
  return {raw.buffer, raw.buffer + raw.buffer_length};
}

// Round trip a C message through the endpoint aware callbacks.
#define CHECK_C(package) \
  do { \
    const auto cpp_bytes = check<package::msg::Top>(#package); \
    const auto * type_support = ROSIDL_GET_MSG_TYPE_SUPPORT(package, msg, Top); \
    auto * sent = package ## __msg__Top__create(); \
    auto * received = package ## __msg__Top__create(); \
    const auto * handle = get_message_typesupport_handle( \
      type_support, rosidl_typesupport_fastrtps_c__identifier); \
    const auto * callbacks = static_cast<const message_type_support_callbacks_t *>(handle->data); \
    std::vector<char> storage(cpp_bytes.begin() + 4, cpp_bytes.end()); \
    eprosima::fastcdr::FastBuffer buffer(storage.data(), storage.size()); \
    eprosima::fastcdr::Cdr cdr(buffer); \
    if (!callbacks->cdr_deserialize(cdr, sent)) { \
      throw std::runtime_error(#package ": C deserialization failed"); \
    } \
    check_endpoint_callbacks( \
      type_support, rosidl_typesupport_fastrtps_c__identifier, sent, received, #package " C"); \
    if (!package ## __msg__Top__are_equal(sent, received)) { \
      throw std::runtime_error(#package ": C endpoint round trip changed the message"); \
    } \
    std::printf("C %s: endpoint callbacks ok\n", #package); \
    package ## __msg__Top__destroy(sent); \
    package ## __msg__Top__destroy(received); \
    results.push_back(cpp_bytes); \
  } while (false)

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  std::vector<std::vector<uint8_t>> results;
  CHECK_C(stockbase_top_msgs);
  CHECK_C(cppbase_top_msgs);
  const auto & stockbase = results[0];
  const auto & cppbase = results[1];
  rclcpp::shutdown();
  if (stockbase != cppbase) {
    std::printf("C++ serialized bytes differ between combinations\n");
    return 1;
  }
  std::printf("C++ serialized bytes identical (%zu bytes)\n", stockbase.size());
  return 0;
}
