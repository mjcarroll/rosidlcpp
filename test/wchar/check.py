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
"""Round trip wchar fields through the Python bindings."""

from rclpy.serialization import deserialize_message, serialize_message
from wide_msgs.msg import Wide

message = Wide(
    keyed=['k', '\x00'], before=7, one='\u00e9', fixed=['a', '\u4e2d', '\uffff'],
    unbounded=['b', 'c'], bounded=['d'], after=0x01020304)
assert deserialize_message(serialize_message(message), Wide) == message

for field, value in (('one', '\U0001f600'), ('fixed', ['a', '\U0001f600', 'b']),
                     ('unbounded', ['\U0001f600'])):
    try:
        setattr(Wide(check_fields=True), field, value)
    except AssertionError:
        pass
    else:
        raise AssertionError(f'{field} accepted a character wider than 16 bits')
    unchecked = Wide(check_fields=False)
    setattr(unchecked, field, value)
    try:
        serialize_message(unchecked)
    except ValueError:
        pass
    else:
        raise AssertionError(f'{field} was truncated instead of rejected')
print('python wchar round trip ok')
