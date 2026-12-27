#!/usr/bin/env python3
from pathlib import Path
import sys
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
        print("PASS: 17 default bypass cases and four dynamic Sky modes exactly match Stage 2")
    finally:
        engine.write_bytes(original)
    master.verify(root)

if __name__=="__main__":
    main(Path(sys.argv[1]).resolve())
