#!/usr/bin/env python3
"""Compile and run the tests with the SDK's own compiler, side by side.   python tools/run_tests.py [engine_test|panel_test]"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
venv = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts" if os.name == "nt" else "bin", "python" + (".exe" if os.name == "nt" else "3"))


def one(name):
    exe = os.path.join(PROJ, "build", name + ".exe")
    r = subprocess.run([venv, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-I" + os.path.join(SDK, "framework"), os.path.join(PROJ, "tests", name + ".cpp"), "-o", exe], capture_output=True, text=True)
    if r.returncode == 0:
        r = subprocess.run([exe], capture_output=True, text=True)
    return "== %s\n%s%s" % (name, r.stdout, r.stderr if r.returncode else ""), r.returncode


os.makedirs(os.path.join(PROJ, "build"), exist_ok=True)
names = sys.argv[1:] or [n for n in ("engine_test", "panel_test") if os.path.exists(os.path.join(PROJ, "tests", n + ".cpp"))]
with ThreadPoolExecutor(2) as ex:
    got = list(ex.map(one, names))
text = "\n".join(t for t, _ in got)
print(text)
with open(os.path.join(PROJ, "build", "tests.txt"), "w", encoding="utf-8", newline="\n") as f:
    f.write(text)
sys.exit(any(c for _, c in got))
