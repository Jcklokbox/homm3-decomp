#!/usr/bin/env python3
"""Link actual built game objects to the synthetic combat fixture instead of AppMain.

Usage: python3 tests/posix/battle_range_test.py <Ninja binary build directory>
First build the ordinary Heroes3 target. The test does not modify any build
objects or executable; its fixture binary and object are temporary.
"""
import pathlib
import shlex
import subprocess
import sys
import tempfile


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    build = pathlib.Path(sys.argv[1]).resolve()
    source = pathlib.Path(__file__).resolve().with_name(sys.argv[2] if len(sys.argv) == 3 else "battle_range.cpp")
    cache = (build / "CMakeCache.txt").read_text()
    ninja = next(line.split("=", 1)[1] for line in cache.splitlines()
                 if line.startswith("CMAKE_MAKE_PROGRAM:"))
    commands = subprocess.check_output([ninja, "-t", "commands", "Heroes3"],
                                       cwd=build, text=True).splitlines()
    compile_line = next(line for line in commands
                        if " -c " in line and line.endswith("/src/Game/findpath.cpp"))
    link_line = next(line for line in reversed(commands)
                     if "PosixMain.dir/Posix/Main.cpp.o" in line and " -o " in line)
    with tempfile.TemporaryDirectory(prefix="homm3-battle-range-") as folder:
        obj = str(pathlib.Path(folder) / "fixture.o")
        binary = str(pathlib.Path(folder) / "fixture")
        cc = shlex.split(compile_line)
        cc[cc.index("-o") + 1] = obj
        cc[cc.index("-c") + 1] = str(source)
        for option in ("-MT", "-MF"):
            if option in cc:
                at = cc.index(option)
                del cc[at:at + 2]
        if "-MD" in cc:
            cc.remove("-MD")
        subprocess.run(cc, cwd=build, check=True)
        link = shlex.split(link_line)
        # Ninja's generated CMake link shell wrapper is ': && compiler ... && :'.
        if link[:2] == [":", "&&"] and link[-2:] == ["&&", ":"]:
            link = link[2:-2]
        if "&&" in link or ";" in link:
            raise RuntimeError("Unexpected compound link command")
        main_obj = next(token for token in link if token.endswith("PosixMain.dir/Posix/Main.cpp.o"))
        link[link.index(main_obj)] = obj
        link[link.index("-o") + 1] = binary
        for at, arg in enumerate(link):
            if arg.startswith("--dependency-file="):
                if at > 0 and link[at - 1] == "-Xlinker":
                    del link[at - 1:at + 1]
                else:
                    del link[at]
                break
        subprocess.run(link, cwd=build, check=True)
        result = subprocess.run([binary], cwd=folder)
        if result.returncode == 77:
            raise SystemExit(77)
        result.check_returncode()


if __name__ == "__main__":
    main()
