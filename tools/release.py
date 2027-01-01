#!/usr/bin/env python3
"""Makes a package of the game to give to somebody else, for the system it runs on

    python3 tools/release.py [--server] [--level NAME ...] [--jobs N]

It builds the programs, packs the current game data into pak0.pk3 (tools/pack.py)
and writes release/lynx-<version>-<system>.zip (Windows) or .tar.gz. Only files
that are known to git are in the package, --level adds another level folder.
--server makes a package with only the dedicated server (lynx-server-...).
The version is the tag of the commit, or its hash if it has none.
The own build folder is build-release, so nothing changes in the normal one.
"""
import argparse
import glob
import os
import platform
import re
import shutil
import subprocess
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
BUILD = os.path.join(ROOT, 'build-release')
OUT = os.path.join(ROOT, 'release')
WINDOWS = platform.system() == 'Windows'
PROGRAMS = ('lynx3d', 'lynx3dsv')
RUNTIME = ('vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll') # Visual C++, not every computer has it
DEFAULT_LEVEL = 'crossing/crossing.lbsp'

START = """#!/bin/sh
# ./start.sh starts the game, ./start.sh server [port] [level] a dedicated server
cd "$(dirname "$0")" || exit 1
export LD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
if [ "$1" = server ]; then shift; exec ./lynx3dsv "$@"; fi
exec ./lynx3d "$@"
"""

START_SERVER = """#!/bin/sh
# ./start.sh [port] [level] starts the dedicated server
cd "$(dirname "$0")" || exit 1
export LD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec ./lynx3dsv "$@"
"""


def run(*command):
    subprocess.run(command, cwd=ROOT, check=True)


def output(*command):
    return subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True).stdout.strip()


def find_program(name):
    for folder in (os.path.join(BUILD, 'Release'), BUILD): # Visual Studio has a folder for every configuration
        path = os.path.join(folder, name + ('.exe' if WINDOWS else ''))
        if os.path.isfile(path):
            return path
    sys.exit('The build has no ' + name)


def get_version():
    changed = output('git', 'status', '--porcelain', '--untracked-files=no') != ''
    tag = subprocess.run(['git', 'describe', '--tags', '--exact-match'], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    return (tag.replace('/', '-') or output('git', 'rev-parse', '--short', 'HEAD')) + ('-changed' if changed else '')


def copy_libraries(program, dest, server):
    """SDL, SDL_mixer and GLEW. Everything else is part of the system. A Linux server
    has no desktop, so the package of the dedicated server needs OpenGL and X11, too"""
    if WINDOWS:
        # Next to the program (vcpkg), or in the packages that CMake has used
        cache = open(os.path.join(BUILD, 'CMakeCache.txt'), encoding='utf-8', errors='replace').read()
        prefixes = re.findall(r'^CMAKE_PREFIX_PATH:\w+=(.+)$', cache, re.M)
        folders = [os.path.dirname(program)]
        for prefix in ';'.join(prefixes).split(';'):
            if prefix:
                folders += [os.path.join(prefix, sub) for sub in ('bin', 'bin/x64', 'bin/Release/x64', 'lib/x64')]
        found = {}
        for folder in folders:
            for path in glob.glob(os.path.join(glob.escape(folder), '*.dll')):
                found.setdefault(os.path.basename(path).lower(), path)
        paths = list(found.values())
        names = found.keys()
    else:
        wanted = r'(?!lib(?:c|m|dl|rt|pthread|stdc\+\+|gcc_s)\.)lib' if server else r'lib(?:SDL3|SDL3_mixer|GLEW)\.'
        paths = re.findall(r'^\s*' + wanted + r'\S* => (/\S+)', output('ldd', program), re.M)
        names = [os.path.basename(path).lower() for path in paths]
        dest = os.path.join(dest, 'lib')
        os.makedirs(dest, exist_ok=True)
    for path in paths:
        shutil.copy(path, dest) # follows links
    for library in ('sdl3.', 'sdl3_mixer', 'glew'):
        if not any(library in name for name in names):
            print('Warning: %s was not found, is it linked statically? Copy it into the package if not' % library.strip('.'))


def copy_runtime(dest):
    """The Visual C++ runtime that belongs to the compiler of this build (only Windows)"""
    cache = open(os.path.join(BUILD, 'CMakeCache.txt'), encoding='utf-8', errors='replace').read()
    linker = re.search(r'^CMAKE_LINKER:\w+=(.+)/Tools/MSVC/', cache, re.M) # .../VC/Tools/MSVC/<version>/bin/...
    if not linker:
        sys.exit('No Visual C++ in CMakeCache.txt, where is the runtime?')
    folders = glob.glob(os.path.join(glob.escape(linker[1]), 'Redist', 'MSVC', '*', 'x64', 'Microsoft.VC*.CRT'))
    folders = [f for f in folders if all(os.path.isfile(os.path.join(f, name)) for name in RUNTIME)]
    if not folders:
        sys.exit('The Visual C++ runtime was not found in ' + linker[1])
    newest = max(folders, key=lambda f: [int(n) for n in re.findall(r'\d+', f.replace(linker[1], ''))])
    for name in RUNTIME:
        shutil.copy(os.path.join(newest, name), dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--server', action='store_true', help='only the dedicated server')
    parser.add_argument('--level', action='append', default=[], help='also this folder of baselynx/level')
    parser.add_argument('--jobs', default=str(os.cpu_count() or 4))
    args = parser.parse_args()
    programs = ('lynx3dsv',) if args.server else PROGRAMS

    run('cmake', '-S', '.', '-B', BUILD, '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=OFF')
    run('cmake', '--build', BUILD, '--config', 'Release', '-j', args.jobs, '--target', *programs)

    name = 'lynx-%s%s-%s' % ('server-' if args.server else '', get_version(), platform.system().lower())
    package = os.path.join(OUT, name)
    shutil.rmtree(package, ignore_errors=True)
    os.makedirs(os.path.join(package, 'baselynx'))

    for program in programs:
        shutil.copy(find_program(program), package)
    copy_libraries(find_program(programs[0]), package, args.server)
    if WINDOWS:
        copy_runtime(package)

    levels = [arg for level in args.level for arg in ('--level', level)]
    run(sys.executable, os.path.join('tools', 'pack.py'), *levels, os.path.join(package, 'baselynx', 'pak0.pk3'))

    # Without the level of game.cfg, the game could not start
    with open(os.path.join(ROOT, 'game', 'game.cfg'), encoding='utf-8') as f:
        config = f.read()
    level = re.search(r'^level\s+"(.+)"', config, re.M)
    known = output('git', 'ls-files', 'game/baselynx/level').splitlines()
    if level and level[1].split('/')[0] not in args.level and 'game/baselynx/level/' + level[1] not in known:
        print('The level %s is not in the package, game.cfg starts with %s' % (level[1], DEFAULT_LEVEL))
        config = config[:level.start(1)] + DEFAULT_LEVEL + config[level.end(1):]
    with open(os.path.join(package, 'game.cfg'), 'w', encoding='utf-8') as f:
        f.write(config)

    shutil.copy(os.path.join(ROOT, 'README.markdown'), os.path.join(package, 'README.txt'))
    for text in ('LICENSE', 'sources.txt'):
        shutil.copy(os.path.join(ROOT, text), package)
    if not WINDOWS:
        start = os.path.join(package, 'start.sh')
        with open(start, 'w', encoding='utf-8') as f:
            f.write(START_SERVER if args.server else START)
        os.chmod(start, 0o755)

    archive = shutil.make_archive(package, 'zip' if WINDOWS else 'gztar', OUT, name)
    print('%s: %.0f MB' % (archive, os.path.getsize(archive)/1e6))


if __name__ == '__main__':
    main()
