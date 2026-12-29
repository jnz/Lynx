#!/usr/bin/env python3
"""Packs the game data into a .pk3 file (a zip file), see src/Files.h

    python3 tools/pack.py [--all] [--level NAME ...] [output]

Default output: game/baselynx/pak0.pk3. The game needs this file, game.cfg and the
program, but not the folders with the single files.
Only files that are known to git are packed, so nothing gets into a release by
accident. --level adds one other level folder, --all adds everything.
"""
import argparse
import os
import subprocess
import sys
import zipfile

BASE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'game', 'baselynx')
STORED = ('.jpg', '.png', '.ogg') # these are already compressed
NEVER = ('.pk3', '.pyc', '.blend')


def files_of_git():
    out = subprocess.run(['git', 'ls-files', '-z', '.'], cwd=BASE, capture_output=True, check=True).stdout
    return [name for name in out.decode().split('\0') if name]


def files_of_folder(folder):
    out = []
    for path, _, names in os.walk(os.path.join(BASE, folder)):
        out += [os.path.relpath(os.path.join(path, name), BASE).replace(os.sep, '/') for name in names]
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('output', nargs='?', default=os.path.join(BASE, 'pak0.pk3'))
    parser.add_argument('--all', action='store_true', help='also files that are not in git')
    parser.add_argument('--level', action='append', default=[], help='also this folder of baselynx/level')
    args = parser.parse_args()

    known = files_of_git()
    names = set(known)
    for level in args.level:
        found = files_of_folder('level/' + level)
        if not found:
            sys.exit('No such level: ' + level)
        names |= set(found)
    if args.all:
        names |= set(files_of_folder('.'))
    names = sorted(n for n in names if not n.lower().endswith(NEVER) and os.path.isfile(os.path.join(BASE, n)))

    seen = {}
    for name in names: # the game doesn't distinguish them in an archive
        if seen.setdefault(name.lower(), name) != name:
            sys.exit('Only upper and lower case are different: %s, %s' % (seen[name.lower()], name))

    tmp = args.output + '.tmp' # a running game never sees half a file
    with zipfile.ZipFile(tmp, 'w') as pak:
        for name in names:
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)) # the same files always give the same archive
            info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_STORED if name.lower().endswith(STORED) else zipfile.ZIP_DEFLATED
            with open(os.path.join(BASE, name), 'rb') as f:
                pak.writestr(info, f.read(), compresslevel=9)
    os.replace(tmp, args.output)
    print('%s: %i files, %.1f MB' % (os.path.normpath(args.output), len(names), os.path.getsize(args.output)/1e6))
    extra = sorted({'/'.join(n.split('/')[:2]) for n in set(names) - set(known)})
    if extra:
        print('Not in git, check the rights before you publish it: ' + ', '.join(extra))


if __name__ == '__main__':
    main()
