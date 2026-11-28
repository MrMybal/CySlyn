"""Cross-compile CySlyn (static libraries + private SDL3) for Android with the NDK. Never downloads anything.

Produces build/android-<abi>/libcyslyn_core.a, libcyslyn_vulkan_surface.a and _deps/sdl3-build/libSDL3.a.
The APK side (SDLActivity Java glue from SDL3's android-project/, the SDL_main entry point, packaging) belongs
to the consumer (Cyngine): see docs/ConsumerHandoff.md.

Usage: python scripts/build_android.py [--ndk PATH] [--abi arm64-v8a] [--api 24] [--sdl3 PATH] [--install]
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VS_CMAKE = Path(r'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake')


def find_ndk(explicit):
    candidates = [explicit, os.environ.get('ANDROID_NDK_HOME'), os.environ.get('ANDROID_NDK_ROOT'), os.environ.get('ANDROID_NDK')]
    sdk = os.environ.get('ANDROID_SDK_ROOT') or os.environ.get('ANDROID_HOME') or str(Path.home() / 'AppData/Local/Android/Sdk')
    ndk_dir = Path(sdk) / 'ndk'
    if ndk_dir.is_dir():
        versions = sorted((p for p in ndk_dir.iterdir() if (p / 'build/cmake/android.toolchain.cmake').is_file()),
                          key=lambda p: [int(x) if x.isdigit() else 0 for x in p.name.split('.')])
        candidates += [str(v) for v in reversed(versions)]
    for c in candidates:
        if c and (Path(c) / 'build/cmake/android.toolchain.cmake').is_file():
            return Path(c)
    return None


def tool(name, explicit=None):
    found = explicit or shutil.which(name)
    if not found and sys.platform == 'win32':
        sub = 'CMake/bin/cmake.exe' if name == 'cmake' else 'Ninja/ninja.exe'
        candidate = VS_CMAKE / sub
        if candidate.is_file():
            found = str(candidate)
    return found


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--ndk', help='Android NDK root (default: ANDROID_NDK_HOME or newest NDK in the Android SDK)')
    p.add_argument('--abi', default='arm64-v8a', choices=['arm64-v8a', 'armeabi-v7a', 'x86_64', 'x86'])
    p.add_argument('--api', default='24', help='minimum Android API level (default 24)')
    p.add_argument('--config', default='Release')
    p.add_argument('--sdl3', type=Path, help='local SDL3 source tree (CYSLYN_SDL3_SOURCE_DIR)')
    p.add_argument('--cmake')
    p.add_argument('--ninja')
    p.add_argument('--install', action='store_true', help='also install to build/android-<abi>/install')
    a = p.parse_args()

    ndk = find_ndk(a.ndk)
    if not ndk:
        p.error('Android NDK not found: pass --ndk or set ANDROID_NDK_HOME')
    cmake = tool('cmake', a.cmake)
    ninja = tool('ninja', a.ninja)
    if not cmake or not ninja:
        p.error('CMake 3.24+ and Ninja are required (pass --cmake / --ninja)')
    build = ROOT / 'build' / f'android-{a.abi}'
    args = [cmake, '-S', str(ROOT), '-B', str(build), '-G', 'Ninja', f'-DCMAKE_MAKE_PROGRAM={ninja}',
            f'-DCMAKE_TOOLCHAIN_FILE={ndk / "build/cmake/android.toolchain.cmake"}', f'-DANDROID_ABI={a.abi}',
            f'-DANDROID_PLATFORM=android-{a.api}', f'-DCMAKE_BUILD_TYPE={a.config}', '-DCYSLYN_BUILD_TESTS=OFF',
            '-DCYSLYN_BUILD_EXAMPLES=OFF', '-DCYSLYN_WARNINGS_AS_ERRORS=ON', '-DSDL_ANDROID_JAR=OFF']
    if a.sdl3:
        args.append(f'-DCYSLYN_SDL3_SOURCE_DIR={a.sdl3.resolve()}')
    print(f'NDK: {ndk}\nABI: {a.abi}, API {a.api}')
    subprocess.run(args, cwd=ROOT, check=True)
    subprocess.run([cmake, '--build', str(build), '--parallel'], cwd=ROOT, check=True)
    if a.install:
        subprocess.run([cmake, '--install', str(build), '--prefix', str(build / 'install')], cwd=ROOT, check=True)
    for lib in ('libcyslyn_core.a', 'libcyslyn_vulkan_surface.a', '_deps/sdl3-build/libSDL3.a', 'libmain.so'):
        path = build / lib
        print(f'{"OK " if path.is_file() else "MISSING"} {path.relative_to(ROOT)} '
              f'({path.stat().st_size // 1024} KiB)' if path.is_file() else f'MISSING {lib}')


if __name__ == '__main__':
    main()
