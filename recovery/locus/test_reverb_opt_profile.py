#!/usr/bin/env python3
"""Full production mixer comparison to the frozen V4 reference overlay."""
from pathlib import Path
import os, sys, subprocess, hashlib
import master_reverb_profile as master
import test_resonator_profile as rs
import test_sky_profile as skytest

def cases():
    setup=["master 800","frames 10"]
    glo=["btn GLO","frames 1","btn GLO up","frames 2"]*2
    excite=["frames 12","key 7 down","frames 3","key 7 up","frames 20",
            "key 9 down","key 12 down","key 16 down","frames 15",
            "key 9 up","key 12 up","key 16 up","frames 60"]
    for level in (0,6,12,25):
        for monitor in (0,1,2):
            yield f"send-{level}-monitor-{monitor}",setup+glo+[
                f"knob ALGO {level}","knob PRESET 25","knob SELECT 1"]+[
                "knob K4 1"]*monitor+excite+["knob SELECT -1","frames 120",
                "knob SELECT 1"]+excite
    for mode in range(4):
        # Exercise the actual Sky modes, USB input, freezes, live notes and
        # ramps with master reverb already enabled.
        yield f"sky-mode-{mode}",setup+glo+[
            "knob ALGO 25","knob PRESET 25","knob SELECT 1",
            "btn HOME","frames 1","btn HOME up","frames 2"]+skytest.commands(mode,True)

def main(root):
    master.verify(root)
    engine=root/master.sky.ENGINE
    opt=engine.read_bytes()
    reference=master.expected(root, reference=True)[master.sky.ENGINE]
    assert opt!=reference
    out=root/"build/rs-opt"
    out.mkdir(parents=True,exist_ok=True)
    script=out/"build.sim"; script.write_text("frames 1\n")
    try:
        for label,src in (("reference",reference),("optimized",opt)):
            engine.write_bytes(rs.trace_source(src))
            subprocess.run([sys.executable,"tools/sim.py",str(script)],cwd=root,check=True)
            for name,lines in cases():
                stem=out/f"{label}-{name}"
                env=dict(os.environ,RS_RINGS_TRACE=str(stem.with_suffix(".rings")),
                         RS_MIX_TRACE=str(stem.with_suffix(".mix")))
                subprocess.run([str(root/"build/host/sim")],cwd=root,env=env,
                    input="\n".join(lines+[f"wav {stem.with_suffix('.wav')}","quit"])+"\n",text=True,check=True)
        total=0
        for name,_ in cases():
            for suffix in (".rings",".mix",".wav"):
                a=(out/f"reference-{name}").with_suffix(suffix).read_bytes()
                b=(out/f"optimized-{name}").with_suffix(suffix).read_bytes()
                assert a and a==b,(name,suffix,hashlib.sha256(a).hexdigest(),hashlib.sha256(b).hexdigest())
                if suffix==".mix":total+=len(a)//8
        print("PASS: V4 exact integrated audio, raw Rings and mixer traces across 16 cases,",total,"stereo frames")
    finally:
        engine.write_bytes(opt)
    master.verify(root)

if __name__=="__main__": main(Path(sys.argv[1]).resolve())
