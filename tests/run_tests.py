"""Runs the firmware's tests on a PC, against a simulated amp, WiFi radio and flash.

    python tests/run_tests.py

Needs a C++17 compiler: g++ or clang++ (or one named in CXX), or on Windows the
Visual Studio Build Tools. The tests of the web page need Node.js.
"""
import glob, os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parent
PROGRAMS = {
    "test_volume": ["VolumeControl.cpp", "Azur851A.cpp"],
    "test_wifi": ["WifiSetup.cpp"],
    "test_sketch": ["VolumeControl.cpp", "Azur851A.cpp", "WifiSetup.cpp"],
}


def find_compiler():
    """Returns (command, environment, is_msvc)."""
    for name in (os.environ.get("CXX"), "g++", "clang++"):
        if name and shutil.which(name):
            return [name], None, False
    tools = sorted(glob.glob(r"C:\Program Files*\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*"))
    kits = sorted(glob.glob(r"C:\Program Files (x86)\Windows Kits\10\Include\*\ucrt"))
    if not tools or not kits:
        sys.exit("No C++ compiler found (g++, clang++ or Visual Studio Build Tools).")
    vc, include = Path(tools[-1]), Path(kits[-1]).parent
    lib = include.parent.parent / "Lib" / include.name
    env = dict(os.environ,
               INCLUDE=f"{vc / 'include'};{include / 'ucrt'}",
               LIB=f"{vc / 'lib' / 'x64'};{lib / 'ucrt' / 'x64'};{lib / 'um' / 'x64'}")
    return [str(vc / "bin" / "Hostx64" / "x64" / "cl.exe")], env, True


def build_and_run(name, sources, build, compiler):
    command, env, msvc = compiler
    folder = build / name
    folder.mkdir()
    files = [str(TESTS / f"{name}.cpp")] + [str(ROOT / s) for s in sources]
    includes = [f"-I{p}" for p in (TESTS / "stubs", TESTS, ROOT, build)]
    if msvc:
        flags = ["-nologo", "-O2", "-EHsc", "-std:c++17", "-D_CRT_SECURE_NO_WARNINGS", "-Fe:test.exe"]
    else:
        flags = ["-std=c++17", "-O2", "-o", "test.exe"]
    result = subprocess.run(command + flags + includes + files, cwd=folder, env=env, capture_output=True, text=True)
    if result.returncode:
        return False, f"{name}: does not compile\n{result.stdout}{result.stderr}"
    try:
        result = subprocess.run([str(folder / "test.exe")], cwd=folder, capture_output=True, text=True, timeout=60)
    except subprocess.TimeoutExpired:
        return False, f"{name}: still running after a minute\n"
    return result.returncode == 0, result.stdout + result.stderr


def like_arduino(sketch):
    """Declares every function above the first one, as the Arduino IDE does. A type that is used
    in such a declaration but comes later in the sketch is an error there, so here too."""
    found = list(re.finditer(r"^(?!struct|class|enum)(\w[\w:<>&*, ]*[ &*]\w+\((.*)\)) \{", sketch, re.M))
    assert len(found) >= len(re.findall(r"^\}$", sketch, re.M)), "a function in the sketch was not recognised"
    declarations = "".join(f"{f[1]};\n" for f in found if "=" not in f[2])
    at = found[0].start()
    return sketch[:at] + declarations + sketch[at:]


def run_page_tests():
    if not shutil.which("node"):
        return False, "web page: NOT TESTED, Node.js is not installed\n"
    try:
        result = subprocess.run(["node", str(TESTS / "test_page.js")], capture_output=True, text=True, encoding="utf-8", timeout=60)
    except subprocess.TimeoutExpired:
        return False, "web page: still running after a minute\n"
    return result.returncode == 0, result.stdout + result.stderr


def main():
    compiler = find_compiler()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temp:
        build = Path(temp)
        # The page itself is left out: it is too long a string for some compilers.
        sketch = (ROOT / "Azur851A-ESP32.ino").read_text(encoding="utf-8")
        page = '#include "webpage.h"'
        assert page in sketch
        sketch = like_arduino(sketch.replace(page, 'const char INDEX_HTML[] = "the page";'))
        # A password for updates, whatever secrets.h says. The test also tries it without one.
        config = '#include "config.h"'
        assert config in sketch
        sketch = sketch.replace(config, config + "\n#undef OTA_PASSWORD\n#define OTA_PASSWORD testOtaPassword")
        (build / "sketch.inc").write_text(sketch, encoding="utf-8")
        with ThreadPoolExecutor() as pool:
            page_result = pool.submit(run_page_tests)
            results = list(pool.map(lambda p: build_and_run(p[0], p[1], build, compiler), PROGRAMS.items()))
            results.append(page_result.result())
    for _, output in results:
        print(output, end="")
    return 0 if all(ok for ok, _ in results) else 1


if __name__ == "__main__":
    sys.exit(main())
