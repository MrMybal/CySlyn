"""End-to-end validation of CySlyn on the current host. Never downloads anything.

Steps (each recorded in build/validation-report.json):
  1. headless   Null-only build (CYSLYN_WITH_SDL3=OFF) + CTest
  2. full       SDL3 build with tests + examples (warnings counted) + CTest (SDL offscreen driver, CI-safe)
  3. desktop    (--real-desktop) the SDL suites again on the native video driver with hidden windows
  4. examples   automated runs (--headless / --frames)
  5. install    cmake --install <full build> --prefix build/install, header leak scan of the installed tree
  6. consumer   out-of-tree find_package(CySlyn) project (tests/consumer) built and run against build/install
  7. android    (--android) scripts/build_android.py link-closure build

Usage: python scripts/validate.py [--real-desktop] [--android] [--prefix build/install] [--keep-going]
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from build import find_cmake  # noqa: E402

WIN = sys.platform == 'win32'
FORBIDDEN = re.compile(r'#\s*include\s*[<"](SDL3/|SDL\.h|windows\.h|vulkan/|X11/|wayland-|Cocoa/|AppKit/|UIKit/|android/|jni\.h)')


class Validation:
    def __init__(self, keep_going):
        self.steps = []
        self.keep_going = keep_going
        self.failed = False

    def run(self, name, func):
        print(f'\n=== {name} ===', flush=True)
        start = time.time()
        try:
            details = func() or {}
            ok = details.pop('ok', True)
        except subprocess.CalledProcessError as e:
            ok, details = False, {'error': f'command failed ({e.returncode}): {" ".join(map(str, e.cmd))}'}
        except Exception as e:  # noqa: BLE001 - report every failure in the JSON
            ok, details = False, {'error': str(e)}
        details.update(name=name, ok=ok, seconds=round(time.time() - start, 1))
        self.steps.append(details)
        print(f'--- {name}: {"OK" if ok else "FAILED"} {details.get("error", "")}', flush=True)
        if not ok:
            self.failed = True
            if not self.keep_going:
                raise SystemExit(self.report())
        return ok

    def report(self):
        path = ROOT / 'build' / 'validation-report.json'
        path.parent.mkdir(parents=True, exist_ok=True)
        payload = {'host': sys.platform, 'ok': not self.failed, 'steps': self.steps}
        path.write_text(json.dumps(payload, indent=2), encoding='utf-8')
        print(f'\nreport: {path.relative_to(ROOT)}  ->  {"ALL OK" if not self.failed else "FAILURES"}')
        return 0 if not self.failed else 1


def sh(args, cwd=ROOT, env=None, capture=False):
    print('$', ' '.join(map(str, args)), flush=True)
    if capture:
        r = subprocess.run(args, cwd=cwd, env=env, check=True, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           encoding='utf-8', errors='replace')
        return r.stdout
    subprocess.run(args, cwd=cwd, env=env, check=True)
    return ''


def bin_dir(preset):
    base = ROOT / 'build' / preset
    return base / 'Release' if (base / 'Release').is_dir() else base


def exe(name):
    return name + '.exe' if WIN else name


def count_warnings(log):
    own = [l for l in log.splitlines()
           if re.search(r'warning( [A-Z]+\d+)?:', l) and 'third_party' not in l and '_deps' not in l and 'SDL3' not in l]
    return sorted(set(own))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--cmake')
    p.add_argument('--real-desktop', action='store_true', help='also run SDL suites on the native video driver (hidden windows; exclusive fullscreen may switch the monitor mode briefly)')
    p.add_argument('--android', action='store_true', help='also run scripts/build_android.py')
    p.add_argument('--prefix', type=Path, default=ROOT / 'build' / 'install')
    p.add_argument('--keep-going', action='store_true')
    a = p.parse_args()
    cmake = find_cmake(a.cmake)
    if not cmake:
        p.error('CMake 3.24+ is required; pass --cmake PATH')
    ctest = str(Path(cmake).with_name('ctest.exe' if WIN else 'ctest'))
    if not Path(ctest).is_file():
        ctest = shutil.which('ctest') or ctest
    headless_preset = 'windows-x64-headless' if WIN else 'portable-headless'
    full_preset = 'windows-x64-tests' if WIN else 'portable-tests'
    v = Validation(a.keep_going)

    def headless():
        log = sh([cmake, '--preset', headless_preset], capture=True)
        log += sh([cmake, '--build', '--preset', headless_preset, '--parallel'], capture=True)
        sh([ctest, '--preset', headless_preset])
        warnings = count_warnings(log)
        return {'ok': not warnings, 'warnings': warnings}

    def full():
        log = sh([cmake, '--preset', full_preset], capture=True)
        log += sh([cmake, '--build', '--preset', full_preset, '--parallel'], capture=True)
        out = sh([ctest, '--preset', full_preset], capture=True)
        print(out)
        warnings = count_warnings(log)
        return {'ok': not warnings and '100% tests passed' in out, 'warnings': warnings,
                'ctest': [l.strip() for l in out.splitlines() if 'Test #' in l]}

    def desktop():
        driver = 'windows' if WIN else ('cocoa' if sys.platform == 'darwin' else
                                        ('x11' if os.environ.get('DISPLAY') else 'wayland'))
        env = dict(os.environ, CYSLYN_TEST_VIDEO_DRIVER=driver)
        out = sh([str(bin_dir(full_preset) / exe('cyslyn_tests')), 'scancodeParity', 'sdl3Smoke', 'sdl3Events', 'vulkanSurface'], env=env, capture=True)
        print(out)
        return {'driver': driver, 'ok': ' 0 failure(s)' in out, 'output': out.splitlines()[-12:]}

    def examples():
        b = bin_dir(full_preset)
        outputs = {}
        for args in (['cyslyn_example_MultiWindowAndFullscreen', '--headless', '--frames', '8'],
                     ['cyslyn_example_MonitorHdrInspector', '--headless'],
                     ['cyslyn_example_MultiWindowAndFullscreen', '--driver', 'offscreen', '--frames', '8'],
                     ['cyslyn_example_LiveResize', '--driver', 'offscreen', '--frames', '8']):
            out = sh([str(b / exe(args[0]))] + args[1:], capture=True)
            outputs[' '.join(args)] = out.splitlines()[-2:]
        return {'runs': outputs}

    def install():
        if a.prefix.exists():
            shutil.rmtree(a.prefix)
        sh([cmake, '--install', str(ROOT / 'build' / full_preset), '--config', 'Release', '--prefix', str(a.prefix)])
        leaks = []
        headers = list((a.prefix / 'include' / 'cyslyn').rglob('*.h')) + list((a.prefix / 'include' / 'cyslyn').rglob('*.inl'))
        for h in headers:
            for n, line in enumerate(h.read_text(encoding='utf-8').splitlines(), 1):
                if FORBIDDEN.search(line):
                    leaks.append(f'{h.relative_to(a.prefix)}:{n}: {line.strip()}')
        config = a.prefix / 'lib' / 'cmake' / 'CySlyn' / 'CySlynConfig.cmake'
        licences = sorted(str(p.relative_to(a.prefix)) for p in (a.prefix / 'share' / 'CySlyn' / 'licenses').glob('*'))
        return {'ok': not leaks and config.is_file() and len(licences) == 2, 'prefix': str(a.prefix), 'headers': len(headers),
                'leaks': leaks, 'licences': licences}

    def consumer():
        build = ROOT / 'build' / 'consumer'
        if build.exists():
            shutil.rmtree(build)
        gen = ['-G', 'Visual Studio 17 2022', '-A', 'x64'] if WIN else ['-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release']
        sh([cmake, '-S', str(ROOT / 'tests' / 'consumer'), '-B', str(build), *gen, f'-DCMAKE_PREFIX_PATH={a.prefix}'])
        sh([cmake, '--build', str(build), '--config', 'Release'])
        binary = build / 'Release' / 'cyslyn_consumer.exe' if WIN else build / 'cyslyn_consumer'
        out = sh([str(binary)], capture=True)
        print(out)
        return {'ok': 'consumer: OK' in out, 'output': out.splitlines()}

    def android():
        sh([sys.executable, str(ROOT / 'scripts' / 'build_android.py')])
        lib = ROOT / 'build' / 'android-arm64-v8a' / 'libmain.so'
        return {'ok': lib.is_file(), 'libmain_kib': lib.stat().st_size // 1024 if lib.is_file() else 0}

    v.run('headless', headless)
    v.run('full', full)
    if a.real_desktop:
        v.run('desktop', desktop)
    v.run('examples', examples)
    v.run('install', install)
    v.run('consumer', consumer)
    if a.android:
        v.run('android', android)
    return v.report()


if __name__ == '__main__':
    sys.exit(main())
