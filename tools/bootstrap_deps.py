#!/usr/bin/env python3
"""Build pinned native dependencies in an isolated prefix; never modify system packages.

Linux/macOS: python tools/bootstrap_deps.py --prefix /tmp/opencode/rpc-native
Then: cmake -S . -B build-latest -C /tmp/opencode/rpc-native/deps.cmake
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tarfile
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prefix', type=Path, default=Path('.deps'))
    parser.add_argument('--jobs', type=int, default=min(os.cpu_count() or 2, 4))
    args = parser.parse_args()
    prefix = args.prefix.resolve()
    prefix.mkdir(parents=True, exist_ok=True)
    lock = json.loads((Path(__file__).resolve().parents[1] / 'dependencies.json').read_text())

    def download(name):
        spec = lock[name]
        source = prefix / 'src' / f'{name}-{spec["version"]}'
        if source.is_dir():
            return name, source
        archive = prefix / spec['url'].rsplit('/', 1)[-1]
        if not archive.exists():
            urllib.request.urlretrieve(spec['url'], archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != spec['sha256']:
            raise RuntimeError(f'Checksum mismatch: {archive}')
        source.mkdir(parents=True)
        with tarfile.open(archive) as package:
            members = package.getmembers()
            root = members[0].name.split('/')[0]
            destination = source.parent / f'.unpack-{name}'
            package.extractall(destination, filter='data')
            extracted = destination / root
            source.rmdir()
            extracted.rename(source)
        return name, source

    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        sources = dict(pool.map(download, ['boost', 'openssl', 'zlib', 'curl']))

    def run(command, cwd=None):
        print('+', ' '.join(map(str, command)), flush=True)
        subprocess.run(list(map(str, command)), cwd=cwd, check=True)

    openssl = sources['openssl']
    if not (prefix / 'lib' / 'libssl.a').exists():
        if not (openssl / 'Makefile').exists():
            run(['perl', 'Configure', f'--prefix={prefix}', '--libdir=lib', 'no-shared', 'no-tests', '-fPIC'], openssl)
        # Only the headers/libraries are needed; skip OpenSSL CLI tools and docs.
        run(['make', f'-j{args.jobs}', 'build_libs'], openssl)
        run(['make', 'install_dev'], openssl)

    def cmake_build(name, options):
        build = prefix / 'build' / name
        run(['cmake', '-S', sources[name], '-B', build, f'-DCMAKE_INSTALL_PREFIX={prefix}',
             '-DCMAKE_INSTALL_LIBDIR=lib', '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_POSITION_INDEPENDENT_CODE=ON', *options])
        run(['cmake', '--build', build, '--parallel', args.jobs])
        run(['cmake', '--install', build])

    cmake_build('zlib', ['-DZLIB_BUILD_TESTING=OFF'])
    cmake_build('curl', ['-DBUILD_CURL_EXE=OFF', '-DBUILD_TESTING=OFF', '-DBUILD_SHARED_LIBS=OFF',
                        '-DCURL_USE_OPENSSL=ON', f'-DOPENSSL_ROOT_DIR={prefix}',
                        f'-DCMAKE_PREFIX_PATH={prefix}', '-DCURL_USE_LIBPSL=OFF',
                        '-DCURL_ZSTD=OFF', '-DCURL_BROTLI=OFF', '-DUSE_NGHTTP2=OFF', '-DCURL_USE_LIBSSH2=OFF'])
    boost = sources['boost']
    # The b2 archive contains the complete flattened boost/ header tree.
    if not (boost / 'boost' / 'version.hpp').exists():
        run(['./bootstrap.sh'], boost)
        run(['./b2', 'headers'], boost)
    settings = {
        'CMAKE_PREFIX_PATH': str(prefix), 'OPENSSL_ROOT_DIR': str(prefix),
        'OPENSSL_USE_STATIC_LIBS': 'TRUE', 'BOOST_ROOT': str(boost),
        'Boost_NO_SYSTEM_PATHS': 'TRUE',
    }
    (prefix / 'deps.cmake').write_text(''.join(
        f'set({key} "{value}" CACHE STRING "Pinned RPC dependency" FORCE)\n' for key, value in settings.items()))
    print(f'Dependencies ready: cmake -S . -B build-latest -C {prefix / "deps.cmake"}')


if __name__ == '__main__':
    main()
