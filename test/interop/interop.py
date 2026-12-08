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
Check that stock and rosidlcpp generated packages work together.

Source the ROS installation first, then run:

    interop.py --rosidlcpp <rosidlcpp install dir> --work <scratch dir>

Builds a base and a nesting "top" package in both mixed combinations
(stock base with rosidlcpp top, and the reverse), then serializes, publishes
and compares from C++ and Python with rmw_fastrtps_cpp.
"""

import argparse
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'parity'))
import parity  # noqa: E402, I100

BASE_MSG = 'uint8[] data\nuint8[<=8] bounded\nuint8[2] fixed\nstring label\n'
TOP_MSG = '{base}/Blob blob\n{base}/Blob[] blobs\nuint8[] raw\nuint64 big\n'

# label: (generator of the base package, generator of the top package)
COMBINATIONS = {
    'stockbase': ('stock', 'rosidlcpp'),
    'cppbase': ('rosidlcpp', 'stock'),
}


def run(command, env):
    """Run a command and raise with its output if it fails."""
    result = subprocess.run(command, env=env, capture_output=True, text=True,
                            errors='replace', timeout=900)
    if result.returncode:
        output = (result.stdout + result.stderr).splitlines()
        raise RuntimeError(f'{command[0]} failed:\n' + '\n'.join(output[-25:]))
    return result.stdout


def prefix_env(env, prefixes):
    """Return env with the given install prefixes added."""
    env = dict(env)
    site = f'lib/python{sys.version_info.major}.{sys.version_info.minor}/site-packages'
    for variable, sub in (('AMENT_PREFIX_PATH', ''), ('CMAKE_PREFIX_PATH', ''),
                          ('LD_LIBRARY_PATH', 'lib'), ('PYTHONPATH', site)):
        added = [str(p / sub) if sub else str(p) for p in prefixes]
        env[variable] = os.pathsep.join(added + [env.get(variable, '')])
    return env


def main():
    """Build both combinations and run the checks."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rosidlcpp', type=Path)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=8)
    args = parser.parse_args()
    work = args.work.resolve()
    generator_prefixes = parity.rosidlcpp_prefixes(args.rosidlcpp and args.rosidlcpp.resolve())
    stock = parity.stock_environment()

    installed = []
    for label, (base_generator, top_generator) in COMBINATIONS.items():
        base, top = f'{label}_msgs', f'{label}_top_msgs'
        packages = (
            (base, base_generator, {'msg/Blob.msg': BASE_MSG}, ()),
            (top, top_generator, {'msg/Top.msg': TOP_MSG.format(base=base)}, (base,)),
        )
        for name, generator, files, depends in packages:
            source = parity.write_package(work / 'src', name, files, depends)
            env = prefix_env(stock, installed)
            if generator == 'rosidlcpp':
                env = prefix_env(env, generator_prefixes)
            build, install = work / 'build' / name, work / 'install' / name
            run(['cmake', '-S', str(source), '-B', str(build), '-G', 'Unix Makefiles',
                 '-DBUILD_TESTING=OFF',
                 f'-DCMAKE_INSTALL_PREFIX={install}'], env)
            run(['cmake', '--build', str(build), f'-j{args.jobs}', '--target', 'install'], env)
            ran = parity.generators_run(build)
            replaced = {n for n in ran if n.startswith('rosidlcpp_')}
            if bool(replaced) != (generator == 'rosidlcpp') or not ran:
                sys.exit(f'{name} was meant to use {generator} but ran {sorted(ran)}')
            installed.insert(0, install)
            print(f'built {name} with {generator}')

    env = prefix_env(stock, installed)
    env['RMW_IMPLEMENTATION'] = 'rmw_fastrtps_cpp'
    env['ROS_PYTHON_CHECK_FIELDS'] = '1'
    env['ROS_AUTOMATIC_DISCOVERY_RANGE'] = 'LOCALHOST'
    env['ROS_DOMAIN_ID'] = str(os.getpid() % 100)
    build = work / 'build' / 'checker'
    run(['cmake', '-S', str(HERE / 'checker'), '-B', str(build)], env)
    run(['cmake', '--build', str(build), f'-j{args.jobs}'], env)
    print(run([str(build / 'checker')], env), end='')
    print(run([sys.executable, str(HERE / 'check.py')], env), end='')
    return 0


if __name__ == '__main__':
    sys.exit(main())
