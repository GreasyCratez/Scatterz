#!/usr/bin/env python3
"""Scatterz: build and check everything with Akai's MPC Plugin SDK.

    python tools/build_all.py     engine tests, native build, skin + previews, logo check, native + arm32 + arm64,
                                  UI preview, host_sim, demos

The 3D pages are baked separately (python tools/stomp3d/bake.py and ... --page=shift, needs Blender); tools/chassis*/
hold the result, so this needs only Pillow and numpy. MPC_SDK=/path/to/sdk builds it from anywhere else.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SDK = os.path.abspath(os.environ.get("MPC_SDK") or os.path.join(PROJ, "..", ".."))
NAME, SLUG = "Scatterz", "scatterz"


def step(title, cmd, keep=None):
    print("== " + title, flush=True)
    r = subprocess.run(cmd, cwd=SDK, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    print(r.stdout, flush=True)
    if keep:
        with open(os.path.join(PROJ, "build", keep), "w", encoding="utf-8", newline="\n") as f:
            f.write(r.stdout)
    if r.returncode != 0:
        sys.exit("FAILED: " + title)


def main():
    if not os.path.isfile(os.path.join(SDK, "tools", "build.py")):
        sys.exit("No MPC Plugin SDK at %s: put this folder in <sdk>/plugins/ or set MPC_SDK." % SDK)
    py = sys.executable
    build = [py, os.path.join(SDK, "tools", "build.py"), PROJ]
    step("engine and panel tests", [py, os.path.join(HERE, "run_tests.py")])
    step("native build (parameter list for the skin)", build + ["--target", "native"])
    step("skin", [py, os.path.join(HERE, "make_skin.py"), os.path.join(PROJ, "build", "params.json"), os.path.join(PROJ, "skins"),
                  "--preview", os.path.join(PROJ, "docs", "skin-preview")])
    step("logo check", [py, os.path.join(SDK, "plugins", "GreasyCratez-Handbook", "tools", "logo_check.py"), PROJ])
    step("native + arm32 + arm64, validate", build, "build.txt")
    step("UI preview", [py, os.path.join(SDK, "tools", "preview_ui.py"), PROJ], "ui.txt")
    ext = ".dll" if os.name == "nt" else (".dylib" if sys.platform == "darwin" else ".so")
    dll = os.path.join(PROJ, "build", "native", SLUG + ext)
    step("host_sim", [os.path.join(SDK, ".sdk-tools", "host_sim" + (".exe" if os.name == "nt" else "")), dll, "test", "--wav", os.path.join(PROJ, "build", "test.wav")], "host.txt")
    print("\nOutput: " + os.path.join(PROJ, "build", "GreasyCratez - VST - " + NAME))


if __name__ == "__main__":
    main()
