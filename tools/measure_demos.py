#!/usr/bin/env python3
"""Render the demos, then measure each and draw spectrograms + envelopes to build/demos/sheet.png.   python tools/measure_demos.py"""
import glob
import os
import subprocess
import wave

import numpy as np
from PIL import Image, ImageDraw

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK = os.path.abspath(os.path.join(PROJ, "..", ".."))
B = os.path.join(PROJ, "build")
D = os.path.join(B, "demos")
os.makedirs(D, exist_ok=True)
venv = os.path.join(SDK, ".sdk-tools", "zigenv", "Scripts", "python.exe")
exe = os.path.join(B, "demo.exe")
subprocess.run([venv, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-I" + os.path.join(SDK, "framework"), os.path.join(PROJ, "tests", "demo.cpp"), "-o", exe], check=True)
subprocess.run([exe, D], check=True)

tiles = []
for path in sorted(glob.glob(os.path.join(D, "*.wav"))):
    w = wave.open(path)
    a = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2).astype("float32") / 32768
    m = a.mean(1)
    n, hop = 1024, 512
    frames = np.stack([m[i:i + n] * np.hanning(n) for i in range(0, len(m) - n, hop)])
    s = 20 * np.log10(np.abs(np.fft.rfft(frames, axis=1)) / 256 + 1e-7)
    img = Image.fromarray((np.clip((s + 90) / 80, 0, 1) * 255).astype("uint8").T[::-1]).resize((500, 160))
    t = Image.new("RGB", (500, 214), (0, 0, 0))
    t.paste(img.convert("RGB"), (0, 14))
    d = ImageDraw.Draw(t)
    d.text((2, 1), os.path.basename(path)[:-4], fill=(255, 255, 90))
    env = [np.abs(m[int(i * len(m) / 500):int((i + 1) * len(m) / 500)]).max() for i in range(500)]
    for i, v in enumerate(env):
        db = max(0, 1 + 20 * np.log10(v + 1e-9) / 60)
        d.line([(i, 213), (i, 213 - db * 38)], fill=(90, 210, 255))
    tiles.append(t)
    spec = np.abs(np.fft.rfft(m)) ** 2
    f = np.fft.rfftfreq(len(m), 1 / 48000)
    band = lambda lo, hi: 10 * np.log10(spec[(f >= lo) & (f < hi)].sum() / spec.sum() + 1e-12)
    rms = lambda x: 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-9)
    lr = np.corrcoef(a[:, 0], a[:, 1])[0, 1]
    print("%-34s peak %.2f rms %6.1f  tail@6-7s %6.1f  <150 %5.1f  150-2k %5.1f  2k-8k %5.1f  >8k %5.1f  L/R %.2f  dc %.4f" % (
        os.path.basename(path)[:-4], np.abs(a).max(), rms(m[:240000]), rms(m[288000:336000]), band(20, 150), band(150, 2000), band(2000, 8000), band(8000, 24000), lr, abs(m.mean())))
cols = 4
sheet = Image.new("RGB", (cols * 504, ((len(tiles) + cols - 1) // cols) * 218), (60, 60, 60))
for i, t in enumerate(tiles):
    sheet.paste(t, ((i % cols) * 504, (i // cols) * 218))
sheet.save(os.path.join(D, "sheet.png"))
