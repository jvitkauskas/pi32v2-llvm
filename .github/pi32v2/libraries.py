#!/usr/bin/env python3
# Build the C and C++ libraries of the pi32v2 toolchain with an installed one: picolibc, and libc++ with libc++abi
# in one archive, without exceptions and threads. They go where the driver looks for them:
#
#   PREFIX/lib/clang-runtimes/pi32v2/include, include/c++/v1    headers
#   PREFIX/lib/clang-runtimes/pi32v2/lib                        libc.a, libm.a, libc++.a for any pi32v2
#   PREFIX/lib/clang-runtimes/pi32v2/lib/fpu                    the same, using the FPU (-mcpu=r3, ac791n)
#
#   libraries.py --src LLVM_PROJECT --prefix PREFIX --build BUILD_DIR [--picolibc picolibc-VERSION.tar.xz]
#
# It needs CMake, Ninja and Meson. picolibc is downloaded unless given; either way its SHA-256 is checked.
import argparse
import concurrent.futures
import hashlib
import os
import shutil
import subprocess
import sys
import tarfile
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
PICOLIBC = "1.8.12"
PICOLIBC_SHA256 = "64e8c412e1c40fa6eb1a72d2b5cdbcbfe6ceca4cbea454edbad54557ffc747fa"
PICOLIBC_URL = f"https://github.com/picolibc/picolibc/releases/download/{PICOLIBC}/picolibc-{PICOLIBC}.tar.xz"
EXE = ".exe" if sys.platform == "win32" else ""
VARIANTS = {"": [], "fpu": ["-mcpu=ac791n"]}

# what picolibc's headers must know of the target
HEADERS = {"setjmp.h": "#define _JBLEN 14", "ieeefp.h": "#define __IEEE_LITTLE_ENDIAN"}
MESON_OPTIONS = {
    "multilib": "false", "picocrt": "false", "semihost": "false", "tests": "false", "specsdir": "none",
    "buildtype": "plain",
    # __libc_init_array takes the linker script's usual names (__init_array_start), not only __bothinit_array_start
    "initfini": "true",
    # no thread pointer: one errno, and the locks are the application's to define (sys/lock.h)
    "thread-local-storage": "false", "newlib-global-errno": "true",
}
LIBCXX_OPTIONS = {
    "LLVM_ENABLE_RUNTIMES": "libcxxabi;libcxx", "LLVM_INCLUDE_TESTS": "OFF", "LLVM_INCLUDE_DOCS": "OFF",
    "LLVM_ENABLE_PER_TARGET_RUNTIME_DIR": "OFF",
    "LIBCXXABI_BAREMETAL": "ON", "LIBCXXABI_ENABLE_ASSERTIONS": "OFF", "LIBCXXABI_ENABLE_EXCEPTIONS": "OFF",
    "LIBCXXABI_ENABLE_SHARED": "OFF", "LIBCXXABI_ENABLE_THREADS": "OFF", "LIBCXXABI_USE_COMPILER_RT": "ON",
    "LIBCXXABI_USE_LLVM_UNWINDER": "OFF", "LIBCXXABI_SILENT_TERMINATE": "ON", "LIBCXXABI_INSTALL_LIBRARY": "OFF",
    "LIBCXXABI_SHARED_OUTPUT_NAME": "c++abi-shared", "RUNTIMES_USE_LIBC": "picolibc",
    # (CMake's test programs are not linked, so it would find any library or function)
    "LIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL": "OFF", "LIBCXXABI_HAS_PTHREAD_LIB": "OFF",
    "LIBCXX_ENABLE_EXCEPTIONS": "OFF", "LIBCXX_ENABLE_FILESYSTEM": "OFF", "LIBCXX_ENABLE_MONOTONIC_CLOCK": "OFF",
    "LIBCXX_ENABLE_RANDOM_DEVICE": "OFF", "LIBCXX_ENABLE_SHARED": "OFF", "LIBCXX_ENABLE_THREADS": "OFF",
    "LIBCXX_ENABLE_TIME_ZONE_DATABASE": "OFF", "LIBCXX_INCLUDE_BENCHMARKS": "OFF", "LIBCXX_USE_COMPILER_RT": "ON",
    "LIBCXX_STATICALLY_LINK_ABI_IN_STATIC_LIBRARY": "ON", "LIBCXX_SHARED_OUTPUT_NAME": "c++-shared",
    # (std.cppm and std.compat.cppm: they need the source tree's layout)
    "LIBCXX_INSTALL_MODULES": "OFF",
}


def run(log, *cmd, **env):
    """run a command with its output in a file, shown only when it fails"""
    print("+", " ".join(str(c) for c in cmd), flush=True)
    with log.open("w", encoding="utf-8") as f:
        status = subprocess.run([str(c) for c in cmd], stdout=f, stderr=subprocess.STDOUT, env=os.environ | env).returncode
    if status:
        lines = log.read_text(encoding="utf-8", errors="replace").splitlines()
        errors = [n for n, line in enumerate(lines) if "FAILED:" in line or "rror:" in line]
        first = max(0, errors[0] - 2) if errors else 0
        print("\n".join(lines[first:first + 40] + ["..."] + lines[-20:]), flush=True)
        raise SystemExit(f"{cmd[0]} failed ({status}): {log}")


def fresh(d):
    if d.exists():
        shutil.rmtree(d)
    d.mkdir(parents=True)
    return d


def picolibc_source(archive, build):
    """picolibc with this target's machine directory added"""
    if archive is None:
        archive = build / f"picolibc-{PICOLIBC}.tar.xz"
        if not archive.exists():
            print(f"+ download {PICOLIBC_URL}", flush=True)
            part = archive.with_suffix(".part")
            urllib.request.urlretrieve(PICOLIBC_URL, part)
            part.replace(archive)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != PICOLIBC_SHA256:
        sys.exit(f"{archive}: SHA-256 {digest}, not picolibc {PICOLIBC}'s {PICOLIBC_SHA256}")
    src = fresh(build / "picolibc-src")
    with tarfile.open(archive) as t:
        t.extractall(src, filter="data")
    src /= f"picolibc-{PICOLIBC}"
    for lib in ("libc", "libm"):
        shutil.copytree(HERE / "picolibc" / lib, src / lib / "machine" / "pi32v2")
    for name, lines in HEADERS.items():
        header, mark = src / "libc" / "include" / "machine" / name, "#ifdef __lm32__\n"
        text = header.read_text(encoding="utf-8")
        if text.count(mark) != 1:
            sys.exit(f"{header}: no place for pi32v2")
        header.write_text(text.replace(mark, f"#ifdef __PI32V2__\n{lines}\n#endif\n\n{mark}"), encoding="utf-8",
                          newline="\n")
    return src


def picolibc(src, bin_, flags, build, install):
    def quoted(words):
        return "[" + ", ".join("'" + str(w).replace("\\", "/") + "'" for w in words) + "]"
    fresh(build)
    cross = build / "cross.txt"
    cross.write_text(f"""[binaries]
c = {quoted([bin_ / f"clang{EXE}", "--target=pi32v2", *flags, "-nostdlib"])}
ar = {quoted([bin_ / f"llvm-ar{EXE}"])}
strip = {quoted([bin_ / f"llvm-strip{EXE}"])}

[host_machine]
system = 'none'
cpu_family = 'pi32v2'
cpu = 'pi32v2'
endian = 'little'

[properties]
c_args = {quoted(["-Os", f"-ffile-prefix-map={src.as_posix()}=picolibc"])}
skip_sanity_check = true
""", encoding="utf-8", newline="\n")
    out = build / "build"
    run(build / "setup.log", "meson", "setup", *(f"-D{k}={v}" for k, v in MESON_OPTIONS.items()), "-Dincludedir=include", "-Dlibdir=lib",
        "--prefix", "/", "--cross-file", cross, out, src)
    # (Meson takes the prefix for a path of the target system, so it has no drive letter)
    run(build / "build.log", "ninja", "-C", out, "install", DESTDIR=str(install))


def libcxx(src, bin_, flags, build, install, jobs):
    # installed next to the C headers it is built with
    include = install / "include"
    c = ["--target=pi32v2", *flags, "-ffunction-sections", "-fdata-sections", f"-isystem{include.as_posix()}",
         f"-ffile-prefix-map={src.as_posix()}=llvm-project"]
    fresh(build)
    options = {
        "CMAKE_BUILD_TYPE": "MinSizeRel", "CMAKE_INSTALL_PREFIX": install, "CMAKE_SYSTEM_NAME": "Generic",
        "CMAKE_TRY_COMPILE_TARGET_TYPE": "STATIC_LIBRARY", "CMAKE_INSTALL_MESSAGE": "NEVER",
        "CMAKE_AR": bin_ / f"llvm-ar{EXE}", "CMAKE_RANLIB": bin_ / f"llvm-ranlib{EXE}",
        "CMAKE_NM": bin_ / f"llvm-nm{EXE}", "Python3_EXECUTABLE": sys.executable, **LIBCXX_OPTIONS,
    }
    for lang, compiler, extra in (("C", "clang", []), ("CXX", "clang++", ["-nostdinc++", "-D_LIBCPP_SILENT_VERBOSE_ABORT"]), ("ASM", "clang", [])):
        options[f"CMAKE_{lang}_COMPILER"] = bin_ / f"{compiler}{EXE}"
        options[f"CMAKE_{lang}_COMPILER_TARGET"] = "pi32v2"
        options[f"CMAKE_{lang}_FLAGS"] = " ".join(f'"{w}"' if " " in w else w for w in c + extra)
    run(build / "setup.log", "cmake", "-G", "Ninja", "-S", src / "runtimes", "-B", build / "build",
        *(f"-D{k}={v.as_posix() if isinstance(v, Path) else v}" for k, v in options.items()))
    run(build / "build.log", "ninja", "-j", str(jobs), "-C", build / "build", "install-cxx", "install-cxx-headers")


def libraries(src, prefix, build, archive=None):
    bin_ = prefix / "bin"
    build.mkdir(parents=True, exist_ok=True)
    pico = picolibc_source(archive, build)

    def variant(item):
        name, flags = item
        work, install = build / (name or "generic"), build / f"install-{name or 'generic'}"
        fresh(install)
        picolibc(pico, bin_, flags, work / "picolibc", install)
        libcxx(src, bin_, flags, work / "libcxx", install, max(1, (os.cpu_count() or 1) // len(VARIANTS)))
        return install

    with concurrent.futures.ThreadPoolExecutor() as pool:
        installs = dict(zip(VARIANTS, pool.map(variant, VARIANTS.items())))
    dest = fresh(prefix / "lib" / "clang-runtimes" / "pi32v2")
    shutil.copytree(installs[""] / "include", dest / "include")
    for name, install in installs.items():
        lib = dest / "lib" / name
        lib.mkdir(parents=True, exist_ok=True)
        for a in ("libc.a", "libm.a", "libc++.a"):
            shutil.copy(install / "lib" / a, lib / a)
        # one set of headers serves every variant
        for f in (p for p in (install / "include").rglob("*") if p.is_file()):
            if f.read_bytes() != (dest / "include" / f.relative_to(install / "include")).read_bytes():
                sys.exit(f"{f}: not the same in every variant")
    shutil.copy(pico / "COPYING.picolibc", dest / "COPYING.picolibc")
    shutil.copy(src / "libcxx" / "LICENSE.TXT", dest / "LICENSE.libcxx.TXT")
    print(f"libraries: picolibc {PICOLIBC} and libc++ in {dest}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", type=Path, required=True)
    ap.add_argument("--prefix", type=Path, required=True)
    ap.add_argument("--build", type=Path, required=True)
    ap.add_argument("--picolibc", type=Path, default=None)
    a = ap.parse_args()
    libraries(a.src.resolve(), a.prefix.resolve(), a.build.resolve(), a.picolibc and a.picolibc.resolve())


if __name__ == "__main__":
    main()
