"""Build and launch the DREAM C++ command-line application."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path


def executable_candidates(root: Path) -> list[Path]:
    names = ("dream.exe", "dream") if os.name == "nt" else ("dream", "dream.exe")
    directories = (root / "build", root / "build" / "Release", root / "build" / "Debug")
    return [directory / name for directory in directories for name in names]


def main() -> int:
    root = Path(__file__).resolve().parent
    executable = next((path for path in executable_candidates(root) if path.is_file()), None)
    if executable is None:
        cmake = shutil.which("cmake")
        if cmake is None:
            print("CMake was not found. Install CMake 3.20 or newer and follow the README build steps.", file=sys.stderr)
            return 2
        try:
            subprocess.run([cmake, "-S", str(root), "-B", str(root / "build")], check=True, cwd=root)
            subprocess.run([cmake, "--build", str(root / "build"), "--config", "Release"], check=True, cwd=root)
        except subprocess.CalledProcessError as error:
            return error.returncode or 1
        executable = next((path for path in executable_candidates(root) if path.is_file()), None)

    if executable is None:
        print("The DREAM executable was not produced by the build.", file=sys.stderr)
        return 1
    return subprocess.run([str(executable), *sys.argv[1:]], cwd=root, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
