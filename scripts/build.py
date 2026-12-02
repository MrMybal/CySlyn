"""Configure and build the static CySlyn libraries (no test or example is launched).

Default builds never download dependencies. --trace may fetch the pinned CyInsightLib revision.

Usage: python scripts/build.py [--preset windows-x64|portable|...] [--sdl3 PATH] [--headless] [--tests]
                              [--trace] [--cyinsightlib PATH] [--install PREFIX]
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VS_CMAKE = Path(r'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe')


def find_cmake(explicit=None):
    found = explicit or shutil.which('cmake')
    if not found and sys.platform == 'win32' and VS_CMAKE.is_file():
        found = str(VS_CMAKE)
    return found


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--preset', default='windows-x64' if sys.platform == 'win32' else 'portable')
    p.add_argument('--cmake')
    p.add_argument('--sdl3', type=Path, help='local SDL3 source tree (CYSLYN_SDL3_SOURCE_DIR); default: auto-detect')
    p.add_argument('--headless', action='store_true', help='Null backend only (CYSLYN_WITH_SDL3=OFF)')
    p.add_argument('--tests', action='store_true', help='also build tests and examples (does not run them)')
    p.add_argument('--trace', action='store_true', help='instrument CySlyn with the common CyInsightLib runtime')
    p.add_argument('--cyinsightlib', type=Path, help='local CyInsightLib source tree (optional offline override)')
    p.add_argument('--config', default='Release', help='multi-config generators only')
    p.add_argument('--install', type=Path, help='install prefix, e.g. build/install')
    a = p.parse_args()
    cmake = find_cmake(a.cmake)
    if not cmake:
        p.error('CMake 3.24+ is required; pass --cmake PATH')
    configure = [cmake, '--preset', a.preset,
                 '-DCYSLYN_BUILD_TESTS=' + ('ON' if a.tests else 'OFF'),
                 '-DCYSLYN_BUILD_EXAMPLES=' + ('ON' if a.tests else 'OFF'),
                 '-DCYSLYN_TRACE=' + ('ON' if a.trace else 'OFF'),
                 '-DCYSLYN_WITH_SDL3=' + ('OFF' if a.headless else 'ON')]
    if a.cyinsightlib:
        cyinsightlib = a.cyinsightlib.resolve()
        if not (cyinsightlib / 'include/CyInsightLib/Macros.hpp').is_file():
            p.error('--cyinsightlib must point to a CyInsightLib source tree')
        configure.append(f'-DFETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB={cyinsightlib}')
    if a.sdl3:
        sdl3 = a.sdl3.resolve()
        if not (sdl3 / 'include/SDL3/SDL.h').is_file():
            p.error('--sdl3 must point to an SDL3 source tree')
        configure.append(f'-DCYSLYN_SDL3_SOURCE_DIR={sdl3}')
    subprocess.run(configure, cwd=ROOT, check=True)
    subprocess.run([cmake, '--build', '--preset', a.preset, '--config', a.config, '--parallel'], cwd=ROOT, check=True)
    if a.install:
        build_dir = ROOT / 'build' / a.preset
        subprocess.run([cmake, '--install', str(build_dir), '--config', a.config, '--prefix', str(a.install.resolve())],
                       cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
