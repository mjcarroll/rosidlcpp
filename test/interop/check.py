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
"""Python half of interop.py: round trip and publish each combination."""

import importlib
import sys
import time

import rclpy
from rclpy.serialization import deserialize_message
from rclpy.serialization import serialize_message
from rosidl_runtime_py import message_to_ordereddict


def make_message(label):
    """Build the same message content for one combination."""
    top = importlib.import_module(f'{label}_top_msgs.msg').Top
    blob = importlib.import_module(f'{label}_msgs.msg').Blob
    first = blob(data=[1, 2, 3, 4, 5], bounded=[6], fixed=[7, 8], label='blob')
    second = blob(data=[9] * 1000)
    return top(blob=first, blobs=[blob(), second], raw=[10] * 70000, big=2**64 - 1)


def main():
    """Check both combinations, then decode each one as the other."""
    rclpy.init()
    node = rclpy.create_node('checker_py')
    serialized = {}
    messages = {}
    for label in ('stockbase', 'cppbase'):
        sent = messages[label] = make_message(label)
        serialized[label] = serialize_message(sent)
        assert deserialize_message(serialized[label], type(sent)) == sent, label

        received = []
        node.create_subscription(type(sent), f'py_{label}', received.append, 1)
        publisher = node.create_publisher(type(sent), f'py_{label}', 1)
        deadline = time.monotonic() + 20
        while not received and time.monotonic() < deadline:
            publisher.publish(sent)
            rclpy.spin_once(node, timeout_sec=0.05)
        assert received and received[0] == sent, f'{label}: publish failed'
        print(f'Python {label}: serialize and publish ok')
    node.destroy_node()
    rclpy.shutdown()
    # Padding bytes are uninitialized, so decode across combinations instead of comparing bytes.
    for source, target in (('stockbase', 'cppbase'), ('cppbase', 'stockbase')):
        assert len(serialized[source]) == len(serialized[target]), 'serialized sizes differ'
        decoded = deserialize_message(serialized[source], type(messages[target]))
        assert message_to_ordereddict(decoded) == message_to_ordereddict(messages[target]), source
        print(f'Python {source} bytes decode as {target}')


if __name__ == '__main__':
    sys.exit(main())
