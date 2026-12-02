#!/usr/bin/env python3
"""Run clang-format and clang-tidy on project code, excluding third_party.

python tools/check.py format [--fix]
python tools/check.py lint [--build-dir build]
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['format', 'lint'])
    parser.add_argument('--fix', action='store_true')
    parser.add_argument('--build-dir', default='build')
    args = parser.parse_args()
    executable = 'clang-format' if args.action == 'format' else 'clang-tidy'
    if not shutil.which(executable):
        sys.exit(f'{executable} is required. Install the LLVM tooling listed in README.md.')
    files = sorted(path for folder in ['src', 'examples']
                   for path in (ROOT / folder).rglob('*') if path.suffix in ('.cpp', '.hpp'))
    if args.action == 'format':
        flags = ['-i'] if args.fix else ['--dry-run', '--Werror']
        subprocess.run([executable, *flags, *map(str, files)], check=True)
    else:
        failed = False
        for path in files:
            if path.suffix == '.cpp':
                result = subprocess.run([executable, str(path), '-p', str(ROOT / args.build_dir)])
                failed |= result.returncode != 0
        sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
