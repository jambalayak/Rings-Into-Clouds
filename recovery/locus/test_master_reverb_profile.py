#!/usr/bin/env python3
from pathlib import Path
import sys
import os
import struct
import subprocess
import test_resonator_profile as rs
import test_sky_profile as skytest
import master_reverb_profile as master

def main(root):
    master.verify(root)
    output = root/"build/rs-traces"
    engine = root/master.sky.ENGINE
    original = engine.read_bytes()
    try:
        engine.write_bytes(skytest.trace_source(original))
        rs.run_suite(root,output,"master")
        for name, _, _ in rs.test_cases():
            for suffix in (".rings",".mix",".wav"):
                a=(output/("sky-"+name)).with_suffix(suffix).read_bytes()
                b=(output/("master-"+name)).with_suffix(suffix).read_bytes()
                assert a and a==b,(name,suffix)
        for mode in range(4):
            # Preserve the Stage 2 traces before dynamic() writes its outputs.
            base=output/f"mode{mode}-toggle"
            expected={s:base.with_suffix(s).read_bytes() for s in (".rings",".mix",".sky",".wav")}
            actual=skytest.dynamic(root,output,mode,True)
            for s,data in expected.items():
                assert data and data==actual.with_suffix(s).read_bytes(),(mode,s)
        # Exercise actual panel controls and the production mix worker.
        traces=[]
        for enabled in (False,True):
            stem=output/("reverb-on" if enabled else "reverb-off")
            lines=["master 800","frames 10"]
            for _ in range(2):
                lines += ["btn GLO","frames 1","btn GLO up","frames 2"]
            lines += ["knob ALGO 25","knob PRESET 12","frames 2"]
            if enabled: lines += ["knob SELECT 1"]
            lines += ["frames 10","key 7 down","frames 2","key 7 up","frames 25",
                      "key 9 down","key 12 down","frames 3","key 9 up","key 12 up","frames 20"]
            if enabled: lines += ["knob SELECT -1"]
            lines += ["frames 120",f"wav {stem.with_suffix('.wav')}","quit"]
            env=dict(os.environ,RS_RINGS_TRACE=str(stem.with_suffix(".rings")),
                     RS_MIX_TRACE=str(stem.with_suffix(".mix")))
            subprocess.run([str(root/"build/host/sim")],input="\n".join(lines)+"\n",text=True,cwd=root,env=env,check=True)
            traces.append(stem)
        a,b=traces
        assert a.with_suffix(".rings").read_bytes()==b.with_suffix(".rings").read_bytes()
        off,on=[list(struct.iter_unpack("<hhhh",s.with_suffix(".mix").read_bytes())) for s in traces]
        assert len(off)==len(on) and off
        assert all(x[2:]==y[2:] for x,y in zip(off,on))
        dry_energy=sum(v*v for x in off for v in x[:2])
        wet_energy=sum((x[i]-y[i])**2 for x,y in zip(off,on) for i in range(2))
        assert dry_energy>0
        ratio=(wet_energy/dry_energy)**0.5
        print("Integrated wet/dry RMS ratio:",ratio)
        assert ratio>=0.08, "reverb return too quiet"
        assert sum(abs(v)>=32767 for x in on for v in x[:2]) <= sum(abs(v)>=32767 for x in off for v in x[:2])+len(on)//100, "excessive clipping"
        # At 15 ms per simulator frame, inspect the first 150 ms after bypass.
        start=len(on)-120*721
        assert start>=0
        tail=[x[i]-y[i] for x,y in zip(off[start:start+7200],on[start:start+7200]) for i in range(2)]
        assert tail
        rms=(sum(v*v for v in tail)/len(tail))**0.5
        print("Bypass tail RMS (PCM counts):",rms)
        assert rms>=8, "tail too quiet at bypass"
        print("PASS: production panel reverb enable and bypass tail")
        print("PASS: 17 default bypass cases and four dynamic Sky modes exactly match Stage 2")
    finally:
        engine.write_bytes(original)
    master.verify(root)

if __name__=="__main__":
    main(Path(sys.argv[1]).resolve())
