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

#include <cstdio>
#include <vector>

#include "fastcdr/Cdr.h"
#include "fastcdr/FastBuffer.h"
#include "rosidl_runtime_c/primitives_sequence_functions.h"
#include "rosidl_typesupport_fastrtps_cpp/message_type_support.h"
#include "rosidl_typesupport_fastrtps_cpp/message_type_support_decl.hpp"
#include "wide_msgs/msg/detail/wide__rosidl_typesupport_fastrtps_cpp.hpp"
#include "wide_msgs/msg/wide.h"
#include "wide_msgs/msg/wide.hpp"

extern "C" const rosidl_message_type_support_t *
rosidl_typesupport_fastrtps_c__get_message_type_support_handle__wide_msgs__msg__Wide();

using eprosima::fastcdr::Cdr;
using eprosima::fastcdr::CdrVersion;

static std::vector<char> write(
  const message_type_support_callbacks_t * callbacks, const void * message, CdrVersion version)
{
  std::vector<char> raw(1024, 0);
  eprosima::fastcdr::FastBuffer buffer(raw.data(), raw.size());
  Cdr cdr(buffer, Cdr::DEFAULT_ENDIAN, version);
  if (!callbacks->cdr_serialize(message, cdr)) {
    std::puts("serialize failed");
  }
  raw.resize(cdr.get_serialized_data_length());
  return raw;
}

static void read(
  const message_type_support_callbacks_t * callbacks, std::vector<char> raw, void * message,
  CdrVersion version)
{
  eprosima::fastcdr::FastBuffer buffer(raw.data(), raw.size());
  Cdr cdr(buffer, Cdr::DEFAULT_ENDIAN, version);
  if (!callbacks->cdr_deserialize(cdr, message)) {
    std::puts("deserialize failed");
  }
}

int main()
{
  auto c = static_cast<const message_type_support_callbacks_t *>(
    rosidl_typesupport_fastrtps_c__get_message_type_support_handle__wide_msgs__msg__Wide()->data);
  auto cpp = static_cast<const message_type_support_callbacks_t *>(
    rosidl_typesupport_fastrtps_cpp::get_message_type_support_handle<wide_msgs::msg::Wide>()->data);

  wide_msgs::msg::Wide message;
  message.keyed = {u'k', u'\0'};
  message.before = 7;
  message.one = u'a';
  message.fixed = {u'b', u'é', u'￿'};
  message.unbounded = {u'c', u'中', u'd'};
  message.bounded = {u'e'};
  message.after = 0x01020304;

  wide_msgs__msg__Wide c_message;
  wide_msgs__msg__Wide__init(&c_message);
  c_message.keyed[0] = u'k';
  c_message.keyed[1] = u'\0';
  c_message.before = 7;
  c_message.one = u'a';
  c_message.fixed[0] = u'b';
  c_message.fixed[1] = u'é';
  c_message.fixed[2] = u'￿';
  rosidl_runtime_c__wchar__Sequence__init(&c_message.unbounded, 3);
  c_message.unbounded.data[0] = u'c';
  c_message.unbounded.data[1] = u'中';
  c_message.unbounded.data[2] = u'd';
  rosidl_runtime_c__wchar__Sequence__init(&c_message.bounded, 1);
  c_message.bounded.data[0] = u'e';
  c_message.after = 0x01020304;

  int failures = 0;
  for (auto version : {CdrVersion::XCDRv1, CdrVersion::XCDRv2}) {
    const auto from_c = write(c, &c_message, version);
    const auto from_cpp = write(cpp, &message, version);

    wide_msgs::msg::Wide out;
    read(cpp, from_c, &out, version);
    wide_msgs__msg__Wide c_out;
    wide_msgs__msg__Wide__init(&c_out);
    read(c, from_cpp, &c_out, version);

    const bool same = from_c == from_cpp;
    const bool c_to_cpp = out == message;
    const bool cpp_to_c = wide_msgs__msg__Wide__are_equal(&c_out, &c_message);
    const bool sized = c->get_serialized_size(&c_message) == from_c.size();
    std::printf(
      "XCDRv%d wchar same_bytes=%d c_to_cpp=%d cpp_to_c=%d size=%d\n",
      version == CdrVersion::XCDRv1 ? 1 : 2, same, c_to_cpp, cpp_to_c, sized);
    failures += !same + !c_to_cpp + !cpp_to_c + !sized;
    wide_msgs__msg__Wide__fini(&c_out);
  }
  wide_msgs__msg__Wide__fini(&c_message);
  return failures;
}
