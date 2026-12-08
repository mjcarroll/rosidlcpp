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
Compare rosidlcpp output with stock rosidl output.

Source the ROS installation first, then run:

    parity.py --rosidlcpp <rosidlcpp install dir> --work <scratch dir>

--rosidlcpp may be left out if the rosidlcpp packages are already sourced, as
they are under "colcon test".  They are removed again for the stock build.

Each fixture package is built twice, once with the stock generators and once
with rosidlcpp.  Python files are compared as syntax trees, other files
ignoring comments and whitespace outside string literals.
Exits non-zero if a build fails, any file differs, or a build did not run the
generators it was meant to compare.
"""

import argparse
import ast
import collections
import difflib
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
SUFFIXES = ('.h', '.hpp', '.c', '.cpp', '.json', '.py', '.rs', '.toml')
GENERATOR_DIRS = ('rosidl_generator_', 'rosidl_typesupport_')
# Every generator rosidlcpp replaces.  Each one must run and write files.
GENERATORS = tuple(f'rosidl_{name}' for name in (
    'generator_c', 'generator_cpp', 'generator_py', 'generator_rs',
    'generator_type_description', 'typesupport_c', 'typesupport_cpp',
    'typesupport_fastrtps_c', 'typesupport_fastrtps_cpp',
    'typesupport_introspection_c', 'typesupport_introspection_cpp'))
PATH_VARIABLES = (('AMENT_PREFIX_PATH', ''), ('CMAKE_PREFIX_PATH', ''),
                  ('LD_LIBRARY_PATH', 'lib'))

PACKAGE_XML = """<?xml version="1.0"?>
<package format="3">
  <name>{name}</name>
  <version>0.0.0</version>
  <description>parity fixture</description>
  <maintainer email="nobody@example.com">nobody</maintainer>
  <license>Apache-2.0</license>
  <buildtool_depend>ament_cmake</buildtool_depend>
  <buildtool_depend>rosidl_default_generators</buildtool_depend>
{depends}
  <member_of_group>rosidl_interface_packages</member_of_group>
  <export><build_type>ament_cmake</build_type></export>
</package>
"""

CMAKELISTS = """cmake_minimum_required(VERSION 3.20)
project({name})
find_package(ament_cmake REQUIRED)
find_package(rosidl_default_generators REQUIRED)
{finds}
file(GLOB interfaces RELATIVE ${{CMAKE_CURRENT_SOURCE_DIR}}
  msg/*.msg msg/*.idl srv/*.srv action/*.action)
rosidl_generate_interfaces(${{PROJECT_NAME}} ${{interfaces}} {dependencies})
ament_package()
"""


def write_package(root, name, files, depends=()):
    """Create an interface package from a {relative path: text} mapping."""
    package = root / name
    shutil.rmtree(package, ignore_errors=True)
    for relative, text in files.items():
        target = package / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text)
    (package / 'package.xml').write_text(PACKAGE_XML.format(
        name=name, depends='\n'.join(f'  <depend>{d}</depend>' for d in depends)))
    (package / 'CMakeLists.txt').write_text(CMAKELISTS.format(
        name=name,
        finds='\n'.join(f'find_package({d} REQUIRED)' for d in depends),
        dependencies=f'DEPENDENCIES {" ".join(depends)}' if depends else ''))
    return package


def fixtures(root):
    """Write every fixture package and return their paths."""
    packages = []
    for directory in sorted((HERE / 'fixtures').iterdir()):
        files = {
            str(p.relative_to(directory)): p.read_text()
            for p in directory.rglob('*') if p.is_file()}
        # The .idl files name their module after the package.
        packages.append(write_package(root, directory.name, files))

    # A copy of sensor_msgs covers dependencies and common field types.
    prefix = next(
        Path(p) for p in os.environ['AMENT_PREFIX_PATH'].split(':')
        if (Path(p) / 'share' / 'sensor_msgs').is_dir())
    files = {}
    for kind in ('msg', 'srv'):
        for source in (prefix / 'share' / 'sensor_msgs' / kind).glob(f'*.{kind}'):
            files[f'{kind}/{source.name}'] = source.read_text().replace('sensor_msgs/', '')
    packages.append(write_package(
        root, 'parity_sensor_msgs', files, depends=('std_msgs', 'geometry_msgs')))
    return packages


def is_rosidlcpp(prefix):
    """Tell whether an install prefix holds rosidlcpp packages."""
    return any((prefix / 'share').glob('rosidlcpp_*'))


def rosidlcpp_prefixes(root=None):
    """Find rosidlcpp in an install directory, or in the sourced environment."""
    if root is None:
        candidates = [Path(p) for p in os.environ['AMENT_PREFIX_PATH'].split(os.pathsep) if p]
    elif (root / 'share').is_dir():
        candidates = [root]
    else:
        # An isolated colcon install has one prefix per package.
        candidates = sorted(p for p in root.iterdir() if (p / 'share').is_dir())
    found = [p.resolve() for p in candidates if is_rosidlcpp(p)]
    if not found:
        sys.exit(f'No rosidlcpp packages found in {root or "AMENT_PREFIX_PATH"}')
    return found


def stock_environment():
    """Return the environment without any sourced rosidlcpp prefix."""
    env = dict(os.environ)
    for variable in ('AMENT_PREFIX_PATH', 'CMAKE_PREFIX_PATH', 'LD_LIBRARY_PATH',
                     'PYTHONPATH', 'PATH'):
        entries = env.get(variable, '').split(os.pathsep)
        kept = []
        for entry in entries:
            path = Path(entry)
            if entry and not any(is_rosidlcpp(p) for p in (path, *path.parents[:3])):
                kept.append(entry)
        env[variable] = os.pathsep.join(kept)
    return env


def rosidlcpp_environment(prefixes):
    """Return the stock environment with rosidlcpp added."""
    env = stock_environment()
    for variable, sub in PATH_VARIABLES:
        added = [str(p / sub) if sub else str(p) for p in prefixes]
        env[variable] = os.pathsep.join(added + [env.get(variable, '')])
    return env


def generators_run(build_dir):
    """Return the names of the generator executables a build invokes."""
    names = set()
    for make in build_dir.rglob('build.make'):
        for line in make.read_text(errors='replace').splitlines():
            if line.startswith('\t') and '--generator-arguments-file' in line:
                words = shlex.split(line)
                option = next(i for i, w in enumerate(words)
                              if w.startswith('--generator-arguments-file'))
                names.add(Path(words[option - 1]).name)
    return names


def check_provenance(label, build_dir, files):
    """Return what shows that a build did not compare what it should."""
    ran = generators_run(build_dir)
    problems = []
    for stock_name in GENERATORS:
        replacement = stock_name.replace('rosidl_', 'rosidlcpp_', 1)
        wanted, unwanted = (
            (stock_name, replacement) if label == 'stock' else (replacement, stock_name))
        if wanted not in ran:
            problems.append(f'{label} build did not run {wanted}')
        if unwanted in ran:
            problems.append(f'{label} build ran {unwanted}')
        if not any(key.startswith(stock_name + '/') for key in files):
            problems.append(f'{label} build has no files from {stock_name}')
    return problems


def build(package, build_dir, env, jobs):
    """Configure and build a package; return an error string or None."""
    shutil.rmtree(build_dir, ignore_errors=True)
    for command in (
        ['cmake', '-S', str(package), '-B', str(build_dir), '-G', 'Unix Makefiles',
         '-DBUILD_TESTING=OFF'],
        ['cmake', '--build', str(build_dir), f'-j{jobs}', '--', '-k'],
    ):
        result = subprocess.run(command, env=env, capture_output=True, text=True,
                                errors='replace')
        if result.returncode:
            output = (result.stdout + result.stderr).splitlines()
            errors = [x for x in output if re.search(r'error|what\(\)', x, re.I)]
            return '\n'.join((errors or output)[:6])
    return None


def normalize(path, build_dir):
    """Return the significant lines of a generated file."""
    text = path.read_text(encoding='utf-8-sig', errors='replace')
    text = text.replace(str(build_dir), '<build>')
    if path.suffix == '.py':
        # Indentation matters in Python, so compare syntax trees.
        return ast.dump(ast.parse(text), indent=1).splitlines()
    if path.suffix == '.rs':
        # Compare tokens.  Doc comments are part of the code; others are not.
        tokens = re.findall(r'"(?:\\.|[^"\\])*"|//[^\n]*|\w+|\S', text)
        return [t.rstrip() for t in tokens if not t.startswith('//') or t.startswith('///')]
    if path.suffix == '.toml':
        text = re.sub(r'(?m)^#.*$', '', text)
    if path.suffix in ('.h', '.hpp', '.c', '.cpp'):
        # Skip over string literals so that "//" inside one survives.
        text = re.sub(r'("(?:\\.|[^"\\\n])*")|//[^\n]*|/\*.*?\*/',
                      lambda m: m.group(1) or ' ', text, flags=re.S)
    # Drop whitespace everywhere except inside string literals.
    lines = (re.sub(r'("(?:\\.|[^"\\])*")|\s+', lambda m: m.group(1) or '', x)
             for x in text.splitlines())
    return [line for line in lines if line]


def generated(build_dir):
    """Map relative path to path for every generated file."""
    return {
        str(p.relative_to(build_dir)): p
        for p in build_dir.rglob('*')
        if p.suffix in SUFFIXES and p.is_file()
        and p.relative_to(build_dir).parts[0].startswith(GENERATOR_DIRS)
        and not p.name.endswith('__arguments.json')}


# Fixes that stock does not have yet. A file listed here must differ, so that the
# entry is removed once a stock release includes the fix.
EXPECTED_DIFFERENCES = {
    # https://github.com/ros2/rosidl_python/pull/285
    'parity_idl': {
        'rosidl_generator_py/parity_idl/msg/_wide_and_keys.py',
        'rosidl_generator_py/parity_idl/msg/_wide_and_keys_s.c',
    },
}


def main():
    """Run the comparison."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rosidlcpp', type=Path)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--jobs', type=int, default=8)
    parser.add_argument('--diffs', type=int, default=0,
                        help='print the first diff for up to N generators per fixture')
    parser.add_argument('--only', help='run only the fixture with this name')
    args = parser.parse_args()
    work = args.work.resolve()
    prefixes = rosidlcpp_prefixes(args.rosidlcpp and args.rosidlcpp.resolve())
    environments = {'stock': stock_environment(), 'rosidlcpp': rosidlcpp_environment(prefixes)}

    failed = False
    for package in fixtures(work / 'src'):
        name = package.name
        if args.only and args.only != name:
            continue
        outputs = {}
        for label, env in environments.items():
            build_dir = work / label / name
            error = build(package, build_dir, env, args.jobs)
            if error:
                print(f'{name}: {label} BUILD FAILED\n{error}')
                failed = True
            files = generated(build_dir)
            for problem in check_provenance(label, build_dir, files):
                print(f'{name}: {problem}')
                failed = True
            outputs[label] = (build_dir, files)
        (stock_dir, stock), (cpp_dir, cpp) = outputs['stock'], outputs['rosidlcpp']
        differing = []
        for key in sorted(set(stock) | set(cpp)):
            a = normalize(stock[key], stock_dir) if key in stock else []
            b = normalize(cpp[key], cpp_dir) if key in cpp else []
            if a != b:
                differing.append((key, a, b))
        expected = EXPECTED_DIFFERENCES.get(name, set())
        for key in sorted(expected - {k for k, _, _ in differing}):
            print(f'{name}: {key} was expected to differ from stock but does not')
            failed = True
        differing = [d for d in differing if d[0] not in expected]
        counts = collections.Counter(k.split('/')[0] for k, _, _ in differing)
        note = f' ({len(expected)} expected differences)' if expected else ''
        print(f'{name}: {len(differing)} of {len(stock)} files differ {dict(counts)}{note}')
        failed = failed or bool(differing)
        shown = set()
        for key, a, b in differing:
            generator = key.split('/')[0]
            if generator not in shown and len(shown) < args.diffs:
                shown.add(generator)
                diff = difflib.unified_diff(a, b, lineterm='', n=1)
                print(f'--- {key}\n' + '\n'.join(list(diff)[2:20]))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
