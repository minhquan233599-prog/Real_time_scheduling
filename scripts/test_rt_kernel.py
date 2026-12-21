#!/usr/bin/env python3
"""Compile and execute state-transition tests against the production kernel C."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

print("\n========== HOST | Kernel state transitions ==========", flush=True)
root = Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory(prefix="xv6-rt-state-") as directory:
    binary = str(Path(directory) / "rt-state-test")
    compiler = shlex.split(os.environ.get("HOST_CC", "cc"))
    subprocess.run(compiler + ["-std=c11", "-Wall", "-Wextra", "-Werror",
                              "-I.", "tests/rt_kernel_test.c", "-o", binary],
                   cwd=root, check=True)
    subprocess.run([binary], check=True)
