#!/usr/bin/env python3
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
"""
Check wchar fields, which stock Lyrical cannot build and parity cannot cover.

Source the ROS installation first, then run:

    wchar.py --rosidlcpp <rosidlcpp install dir> --work <scratch dir>

Compares the bytes of the C and C++ type supports and round trips from Python.
"""

import argparse
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'interop'))
sys.path.insert(0, str(HERE.parent / 'parity'))
import interop  # noqa: E402, I100
import parity  # noqa: E402

IDL = '''module wide_msgs {
  module msg {
    struct Wide {
      @key wchar keyed[2];
      uint8 before;
      wchar one;
      wchar fixed[3];
      sequence<wchar> unbounded;
      sequence<wchar, 4> bounded;
      uint32 after;
    };
  };
};
'''


def main():
    """Build a package with rosidlcpp and run both checks."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rosidlcpp', type=Path)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=8)
    args = parser.parse_args()
    work = args.work.resolve()
    prefixes = parity.rosidlcpp_prefixes(args.rosidlcpp and args.rosidlcpp.resolve())
    stock = parity.stock_environment()

    source = parity.write_package(work / 'src', 'wide_msgs', {'msg/Wide.idl': IDL}, ())
    build, install = work / 'build' / 'wide_msgs', work / 'install' / 'wide_msgs'
    env = interop.prefix_env(stock, prefixes)
    interop.run(['cmake', '-S', str(source), '-B', str(build), '-G', 'Unix Makefiles',
                 '-DBUILD_TESTING=OFF', f'-DCMAKE_INSTALL_PREFIX={install}'], env)
    interop.run(['cmake', '--build', str(build), f'-j{args.jobs}', '--target', 'install'], env)
    ran = parity.generators_run(build)
    if not ran or any(name.startswith('rosidl_') for name in ran):
        sys.exit(f'wide_msgs was meant to use rosidlcpp but ran {sorted(ran)}')

    env = interop.prefix_env(stock, [install])
    env['ROS_PYTHON_CHECK_FIELDS'] = '1'
    build = work / 'build' / 'checker'
    interop.run(['cmake', '-S', str(HERE / 'checker'), '-B', str(build)], env)
    interop.run(['cmake', '--build', str(build), f'-j{args.jobs}'], env)
    print(interop.run([str(build / 'checker')], env), end='')
    print(interop.run([sys.executable, str(HERE / 'check.py')], env), end='')
    return 0


if __name__ == '__main__':
    sys.exit(main())
