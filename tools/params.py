"""params.py - Scatterz's parameters for the skin, read from the SDK build's build/params.json (src/Scatterz.cpp is the master),
and the Q-Link columns. MIT, (c) 2026 GreasyCratez."""
import json
import os

_PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "params.json")
with open(_PATH, encoding="utf-8") as f:
    PARAMS = json.load(f)["params"]
NAMES = [p["name"] for p in PARAMS]
CHOICES = {p["name"]: p["choices"] for p in PARAMS if p["kind"] == "choice"}
BOOLS = [p["name"] for p in PARAMS if p["kind"] == "bool"]
DEFAULTS = {p["name"]: p["default"] for p in PARAMS}
TEXTS = {p["name"]: (p["display"] + (" " + p["label"] if p["label"] else "")) for p in PARAMS}

# the Q-Link columns, top to bottom (BENT's are in bent_spec.py)
COLUMNS = [["Space", "Dwell", "Mode", "Sync"], ["Preamp", "Filter", "Grit", "Mix"], ["Rate", "Amount", "Wave", "FM Amount"], ["Spread", "Aux Mode", "Aux", "Engage"]]
SHIFT = [["Mod Space", "Mod Dwell", "Mod Filter", "Mod Mix"], ["Mod Preamp", "FM Rate", "Rise", "Fall"],
         ["Morph Space", "Morph Dwell", "Morph Filter", "Morph Mix"], ["Smear", "Duck", "Low Cut", "Dry Kill"]]
