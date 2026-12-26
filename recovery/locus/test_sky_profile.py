#!/usr/bin/env python3
"""Stage 2: exact Stage 1 dry output, all four live Sky modes and tail continuity."""
from pathlib import Path
import hashlib
import json
import os
import struct
import subprocess
import sys
import shutil
import test_resonator_profile as rs
import resonator_profile as stage1
import sky_profile as sky

def trace_source(src):
    src = rs.trace_source(src)
    src = rs.replace(src, b"#include <new>", b"""static FILE* sky_trace() {
  static const char* path = getenv("RS_SKY_TRACE");
  static FILE* f = path ? fopen(path, "wb") : 0;
  return f;
}
#include <new>""")
    return rs.replace(src, rs.MIX_TRACE, rs.MIX_TRACE + b"""
      if (FILE* f = sky_trace()) {
        const uint16_t ramp = static_cast<uint16_t>(sky_ramp);
        fwrite(&ramp, 2, 1, f);
        fwrite(&lt.mode, 1, 1, f);
        fwrite(&lt.sky_enabled, 1, 1, f);
        fwrite(&loc_l[i], sizeof(float), 1, f);
        fwrite(&loc_r[i], sizeof(float), 1, f);
      }""")

def compare_dry(output):
    results = []
    for name, _, modelpoly in rs.test_cases():
        a, b = [output/(label+"-"+name) for label in ("profile","sky")]
        for suffix in (".rings", ".mix", ".wav"):
            av, bv = a.with_suffix(suffix).read_bytes(), b.with_suffix(suffix).read_bytes()
            assert av and av == bv, f"{name}: stage-one {suffix} differs"
        results.append({"case":name,"dry_pcm_sha256":hashlib.sha256(b.with_suffix(".wav").read_bytes()).hexdigest()})
    return results

def commands(mode, toggle):
    # A sustained, controlled test signal fills the effect buffer; route USB
    # only to Sky (no direct USB or Rings excitation). Also play real Rings notes.
    lines = ["master 800", "frames 10", "btn SCL", "frames 1", "btn SCL up", "frames 2",
             "knob K2 18", "frames 5", "btn FX", "frames 1", "btn FX up", "frames 2"]
    for _ in range(mode):
        lines += ["knob SELECT 1", "frames 2"]
    lines += ["knob K1 -13", "knob K2 6", "knob K3 8", "frames 30",
              "btn EDIT", "frames 1", "btn EDIT up", "usbtone 220 -12", "frames 200"]
    for note in (7,11,14,9,16,12,7,14,11,16,9,12):
        lines += [f"key {note} down","frames 2",f"key {note} up","frames 8"]
    lines += ["btn REC","frames 1","btn REC up","frames 10","usbtone 0","frames 8",
              "btn FX","frames 1","btn FX up","frames 2"] # Sky Blend page
    # Mode zero also verifies the K4 explicit BYPASS/ON enum, others EDIT.
    if mode == 0:
        lines += (["knob K4 -1"] if toggle else []) + ["frames 24"]
        lines += (["knob K4 1"] if toggle else []) + ["frames 35"]
    else:
        for n in (24,35):
            lines += (["btn EDIT"] if toggle else []) + ["frames 1"]
            lines += (["btn EDIT up"] if toggle else []) + [f"frames {n-1}"]
    # No new excitation between bypass, re-enable and unfreeze.
    lines += ["btn REC","frames 1","btn REC up","frames 45"]
    return lines

def dynamic(root, output, mode, toggle):
    stem = output/f"mode{mode}-{'toggle' if toggle else 'steady'}"
    env = dict(os.environ, RS_RINGS_TRACE=str(stem.with_suffix(".rings")),
               RS_MIX_TRACE=str(stem.with_suffix(".mix")), RS_SKY_TRACE=str(stem.with_suffix(".sky")))
    text = "\n".join(commands(mode,toggle)+[f"wav {stem.with_suffix('.wav')}","quit"])+"\n"
    subprocess.run([str(root/"build/host/sim")], input=text, text=True, cwd=root, env=env, check=True)
    return stem

def check_dynamic(a,b,mode):
    assert a.with_suffix(".rings").read_bytes() == b.with_suffix(".rings").read_bytes(), "Rings affected by bypass"
    ar, br = [list(struct.iter_unpack("<HBBff", p.with_suffix(".sky").read_bytes())) for p in (a,b)]
    am,bm = [list(struct.iter_unpack("<hhhh", p.with_suffix(".mix").read_bytes())) for p in (a,b)]
    assert len(ar) == len(br) == len(am) == len(bm) and ar
    assert br[-1][1] == mode and 0 in [v[0] for v in br]
    assert all(x[1] == y[1] and struct.pack("<ff",*x[3:]) == struct.pack("<ff",*y[3:]) for x,y in zip(ar,br)), "Clouds state/output changed with bypass"
    changes = []
    last = 0
    for i, (v,m) in enumerate(zip(br,bm)):
        ramp, _, enabled, l, r = v
        assert 0 <= ramp <= 240
        target = 240 if enabled else 0
        assert ramp == last + (1 if last < target else -1 if last > target else 0), ("ramp", i, ramp, last, target)
        if ramp == 0:
            assert m[:2] == m[2:], "settled bypass differs from native dry"
        if ramp == 240 and ar[i][0] == 240:
            assert m[:2] == am[i][:2], "re-enabled mix differs from continuously enabled"
        if ramp != last and (ramp in (0,240)):
            changes.append((i,ramp))
        last = ramp
    assert [v for _,v in changes] == [240,0,240], (mode,changes)
    resumed = changes[-1][0]
    assert any(m[:2] != m[2:] for m in bm[resumed:resumed+8000]), ("no resumed wet tail",mode, max(abs(x) for v in br[resumed:resumed+8000] for x in v[3:]), max(abs(x) for v in br for x in v[3:]))
    assert any(m[:2] != m[2:] for m in am[changes[1][0]:resumed]), ("no wet signal during bypass",mode)
    return {"mode":mode,"frames":len(br),"ramps_completed":[v for _,v in changes],"wet_tail_resumed":True,
            "raw_clouds_match":True,"raw_rings_match":True,"bypass_exact_dry":True}

def main(root):
    stage1.verify(root)
    output = root/"build/rs-traces"
    # Stage 1 regression has produced the traced accepted profile WAV/mixer/Rings files.
    assert (output/"resonator-regression.json").is_file()
    sky.verify(root,apply=True)
    engine=root/sky.ENGINE
    variant=engine.read_bytes()
    try:
        engine.write_bytes(trace_source(variant))
        rs.run_suite(root,output,"sky")
        dry=compare_dry(output)
        wet=[]
        for mode in range(4):
            a=dynamic(root,output,mode,False)
            b=dynamic(root,output,mode,True)
            wet.append(check_dynamic(a,b,mode))
        (output/"sky-regression.json").write_text(json.dumps({"dry":dry,"wet":wet},indent=2)+"\n")
        print(f"PASS {len(dry)} bit-identical Stage 1 dry cases and {len(wet)} native Sky wet/bypass/tail cases")
    finally:
        engine.write_bytes(variant)
    sky.verify(root)

if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
