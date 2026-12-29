#!/usr/bin/env python3
"""Makes a package of the game to give to somebody else, for the system it runs on

    python3 tools/release.py [--level NAME ...] [--jobs N]

It builds the programs, packs the current game data into pak0.pk3 (tools/pack.py)
and writes release/lynx-<version>-<system>.zip (Windows) or .tar.gz. Only files
that are known to git are in the package, --level adds another level folder.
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
DEFAULT_LEVEL = 'urban/urban.lbsp'

START = """#!/bin/sh
# ./start.sh starts the game, ./start.sh server [port] [level] a dedicated server
cd "$(dirname "$0")" || exit 1
export LD_LIBRARY_PATH="$PWD/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
if [ "$1" = server ]; then shift; exec ./lynx3dsv "$@"; fi
exec ./lynx3d "$@"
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


def copy_libraries(program, dest):
    """SDL, SDL_mixer and GLEW. Everything else is part of the system"""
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
        paths = re.findall(r'^\s*lib(?:SDL3|SDL3_mixer|GLEW)\.\S* => (\S+)', output('ldd', program), re.M)
        names = [os.path.basename(path).lower() for path in paths]
        dest = os.path.join(dest, 'lib')
        os.makedirs(dest, exist_ok=True)
    for path in paths:
        shutil.copy(path, dest) # follows links
    for library in ('sdl3.', 'sdl3_mixer', 'glew'):
        if not any(library in name for name in names):
            print('Warning: %s was not found, is it linked statically? Copy it into the package if not' % library.strip('.'))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--level', action='append', default=[], help='also this folder of baselynx/level')
    parser.add_argument('--jobs', default=str(os.cpu_count() or 4))
    args = parser.parse_args()

    run('cmake', '-S', '.', '-B', BUILD, '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTING=OFF')
    run('cmake', '--build', BUILD, '--config', 'Release', '-j', args.jobs, '--target', *PROGRAMS)

    changed = output('git', 'status', '--porcelain', '--untracked-files=no') != ''
    version = output('git', 'rev-parse', '--short', 'HEAD') + ('-changed' if changed else '')
    name = 'lynx-%s-%s' % (version, platform.system().lower())
    package = os.path.join(OUT, name)
    shutil.rmtree(package, ignore_errors=True)
    os.makedirs(os.path.join(package, 'baselynx'))

    for program in PROGRAMS:
        shutil.copy(find_program(program), package)
    copy_libraries(find_program(PROGRAMS[0]), package)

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
            f.write(START)
        os.chmod(start, 0o755)

    archive = shutil.make_archive(package, 'zip' if WINDOWS else 'gztar', OUT, name)
    print('%s: %.0f MB' % (archive, os.path.getsize(archive)/1e6))


if __name__ == '__main__':
    main()
