#!/usr/bin/env python3
"""Compare native Rings and dry mixer PCM against the accepted Locus baseline.
Host-only instrumentation is restored before target compilation.
"""
from pathlib import Path
import os
import struct
import subprocess
import sys
import json
import wave
import hashlib
import resonator_profile as profile
import storage_pool_variant as storage

# Record actual rendered floats, per-tick model/poly, and mixer stereo PCM.
RINGS_ANCHOR = b"    }\n  }\n  rings_us = (fw_ticks() - t0) / 24u;"
RINGS_TRACE = b"""    }
    if (FILE* f = rs_trace("RS_RINGS_TRACE")) {
      fwrite(&rt.model, 1, 1, f);
      fwrite(&rt.poly, 1, 1, f);
      fwrite(b->res_out[t], sizeof(float), kTick, f);
      fwrite(b->res_aux[t], sizeof(float), kTick, f);
    }
  }
  rings_us = (fw_ticks() - t0) / 24u;"""
MIX_ANCHOR = b"      out_fifo[2 * w + 1] = to_s16(stmlib::SoftLimit(r));"
MIX_TRACE = MIX_ANCHOR + b"""
      if (FILE* f = rs_mix_trace()) {
        const float dry = level(707.0f);
        const int16_t s[4] = {out_fifo[2 * w], out_fifo[2 * w + 1],
          to_s16(stmlib::SoftLimit(dry * ro[i])),
          to_s16(stmlib::SoftLimit(dry * ra[i]))};
        fwrite(s, sizeof(int16_t), 4, f);
      }"""
HEAD_ANCHOR = b"#include <new>"
HEAD_TRACE = b"""#include <stdio.h>
#include <stdlib.h>
static FILE* rs_trace(const char* name) {
  static FILE* f = 0;
  if (!f) { const char* p = getenv(name); if (p) f = fopen(p, "wb"); }
  return f;
}
static FILE* rs_mix_trace() {
  static FILE* f = 0;
  if (!f) { const char* p = getenv("RS_MIX_TRACE"); if (p) f = fopen(p, "wb"); }
  return f;
}
#include <new>"""

def replace(src, old, new):
    assert src.count(old) == 1
    return src.replace(old, new)

def trace_source(src):
    return replace(replace(replace(src, HEAD_ANCHOR, HEAD_TRACE), RINGS_ANCHOR, RINGS_TRACE), MIX_ANCHOR, MIX_TRACE)

def test_cases():
    # Separate fresh processes so random seed, voice state and saved data match.
    for model in range(5):
        for poly in range(3):
            lines = ["master 800", "frames 10"]
            for _ in range(model):
                lines += ["knob SELECT 1", "frames 2"]
            for _ in range(poly):
                lines += ["knob ALGO 1", "frames 2"]
            lines += ["frames 12", "key 7 down", "frames 2", "key 7 up", "frames 25",
                      "key 9 down", "key 12 down", "key 16 down", "frames 3",
                      "key 9 up", "key 12 up", "key 16 up", "frames 60",
                      "midi 0x90 69 105", "frames 3", "midi 0x80 69 0", "frames 70"]
            yield f"model{model}-poly{poly}", lines, (model, poly)
    yield "idle", ["master 800", "frames 100"], None
    yield "usb-only", ["master 800", "usbtone 220 -18", "frames 100"], None

def run_suite(root, output, label):
    output.mkdir(parents=True, exist_ok=True)
    script = root / "build/rs-build.sim"
    script.write_text("frames 1\n")
    subprocess.run([sys.executable, "tools/sim.py", str(script)], cwd=root, check=True)
    for name, lines, _ in test_cases():
        path = output / (label + "-" + name)
        env = dict(os.environ, RS_RINGS_TRACE=str(path.with_suffix(".rings")), RS_MIX_TRACE=str(path.with_suffix(".mix")))
        commands = "\n".join(lines + [f"wav {path.with_suffix('.wav')}", "quit"]) + "\n"
        subprocess.run([str(root/"build/host/sim")], input=commands, text=True, cwd=root, env=env, check=True)

def pcm(path):
    with wave.open(str(path), "rb") as w:
        assert w.getnchannels() == 2 and w.getsampwidth() == 2
        return struct.unpack("<" + "h" * (2*w.getnframes()), w.readframes(w.getnframes()))

def compare(output):
    results = []
    for name, _, modelpoly in test_cases():
        base, new = [output / (label + "-" + name) for label in ("base", "profile")]
        a, b = [p.with_suffix(".rings").read_bytes() for p in (base,new)]
        assert a and a == b, f"{name}: Rings trace changed"
        records = list(struct.iter_unpack("<BB96f", a))
        if modelpoly:
            assert records[-1][:2] == modelpoly, (name, records[-1][:2])
            assert any(any(v != 0 for v in row[2:]) for row in records), name
        mixes = [list(struct.iter_unpack("<hhhh", p.with_suffix(".mix").read_bytes())) for p in (base,new)]
        assert mixes[0] and len(mixes[0]) == len(mixes[1])
        assert all(x[2:] == y[:2] == y[2:] for x,y in zip(*mixes)), f"{name}: dry stereo mixer mismatch"
        samples = pcm(new.with_suffix(".wav"))
        peak = max(map(abs, samples))
        # Last ~150 ms of a 1+ second release may be very quiet; measure the
        # 60-frame post-chord tail independently from the next MIDI note.
        if modelpoly:
            assert peak > 0, f"{name}: silent output"
            # MIDI starts after 112+ model/poly*2 host frames; examine earlier tail.
            end = int((10+2*sum(modelpoly)+12+2+25+3+60)*0.015*48077)*2
            start = max(0, end- int(0.66*48077)*2)
            assert any(samples[start:end]), f"{name}: no post-release tail"
        else:
            assert peak == 0, f"{name}: expected silence"
        results.append({"case":name,"raw_rings_sha256":hashlib.sha256(a).hexdigest(),
                        "ticks":len(records),"dry_frames":len(mixes[1]),"output_peak":peak})
    (output/"resonator-regression.json").write_text(json.dumps(results, indent=2)+"\n")
    print(f"PASS {len(results)} cases: exact raw Rings and dry stereo mixer match")

def main(root):
    storage.verify(root)
    engine = root/profile.ENGINE
    base = engine.read_bytes()
    output = root/"build/rs-traces"
    try:
        engine.write_bytes(trace_source(base))
        run_suite(root, output, "base")
    finally:
        engine.write_bytes(base)
    profile.verify(root, apply=True)
    variant = engine.read_bytes()
    try:
        engine.write_bytes(trace_source(variant))
        run_suite(root, output, "profile")
        compare(output)
    finally:
        engine.write_bytes(variant)
    profile.verify(root)

if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
