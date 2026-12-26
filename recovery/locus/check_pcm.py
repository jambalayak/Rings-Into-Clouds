#!/usr/bin/env python3
"""Check that a key-only original host trace produces PCM beyond idle."""
from pathlib import Path
import array
import json
import sys
import wave

root = Path(sys.argv[1])
def read(name):
    with wave.open(str(root / name), "rb") as w:
        assert w.getnchannels() == 2 and w.getsampwidth() == 2
        rate = w.getframerate()
        samples = array.array("h", w.readframes(w.getnframes()))
        if sys.byteorder != "little":
            samples.byteswap()
        return rate, samples

rate_a, idle = read("idle.wav")
rate_b, keys = read("key-only.wav")
assert rate_a == rate_b and len(idle) == len(keys) and len(keys) > 0
assert 48000 <= rate_b <= 48100
peak = max(map(abs, keys))
delta_energy = sum((a-b)**2 for a, b in zip(keys, idle))
assert peak > 16 and delta_energy > 0, (peak, delta_energy)
result = {"rate": rate_b, "frames": len(keys)//2, "key_peak": peak,
          "idle_peak": max(map(abs, idle)), "key_minus_idle_energy": delta_energy}
print(json.dumps(result, indent=2))
(root / "key-only.json").write_text(json.dumps(result, indent=2) + "\n")
