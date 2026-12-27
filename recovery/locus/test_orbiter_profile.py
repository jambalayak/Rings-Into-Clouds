#!/usr/bin/env python3
"""Compare Stage 4 with Stage 5 and execute the production transport."""
import os, subprocess, sys, tempfile
from pathlib import Path
import orbiter_profile as stage
import test_drums_profile as d
import test_reverb_opt_profile as opt

def transport(root):
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp)
        (p/"fw.h").write_text("#define FW_FS_HZ 48000\n#define FW_POOL\n")
        here=Path(__file__).parent
        subprocess.run([os.environ.get("CC","cc"),"-O2","-g","-fsanitize=address,undefined","-fno-sanitize-recover=all",
                        "-I"+tmp,"-I"+str(root/stage.SEQ).rsplit("/",1)[0],
                        str(root/stage.SEQ),str(here/"orbiter/test_sequence.c"),"-o",str(p/"test")],check=True)
        subprocess.run([str(p/"test")],check=True)

def main(root):
    stage.verify(root);transport(root)
    work=root/"build/rs-orbiter";work.mkdir(parents=True,exist_ok=True)
    variant=stage.expected(root);baseline=stage.drums.expected(root)
    baseline[stage.SEQ]=stage.sky.stage1.git(root,"show",f"HEAD:{stage.SEQ}")
    cases=list(opt.cases())+[(f"drums-{n}",d.drum_case(*args)) for n,args in
                            [("dry",(0,0)),("wet",(25,1)),("both",(25,0,True,False,True,True))]]
    try:
        for label,files in (("stage4",baseline),("stage5",variant)):
            for p,data in files.items(): (root/p).write_bytes(data)
            d.build(root,root/stage.sky.ENGINE,files[stage.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"stage4-{name}").with_suffix(ext).read_bytes()
                b=(work/f"stage5-{name}").with_suffix(ext).read_bytes()
                assert a and a==b,(name,ext)
        print("PASS: 19 inactive-sequencer Stage 4 versus Stage 5 exact audio/trace cases")
        setup=["master 800","frames 10","btn SEQ","frames 1","btn SEQ up","frames 2"]
        play=["frames 5","btn PLAY","frames 1","btn PLAY up","frames 120","btn PLAY","frames 1","btn PLAY up","frames 60"]
        def render(name,knobs):
            pcm=d.mix(d.render(root,work/name,setup+knobs+play))
            val=d.rms(pcm);print(name,"RMS",val);return val
        assert render("standard-resonator",[])>1
        assert render("clock-only",["knob SELECT 1","knob ALGO 1","knob K4 -25"])==0
        assert render("standard-drums",["knob SELECT 1","knob ALGO 1","knob K4 -25","knob PRESET 1"])>1
        assert render("orbiter-resonator",["knob SELECT 1","knob ALGO 1","knob K4 25"])>1
        # Standard pattern 2 is empty: with Orbiter drums only, no resonator.
        empty=["btn SEQ","frames 1","btn SEQ up","frames 2","knob SELECT 1","frames 2","btn ARP","frames 1","btn ARP up","frames 2","knob K4 25"]
        assert render("empty-standard",empty)==0
        assert render("orbiter-drums",empty+["knob PRESET 2"])>1
    finally:
        for p,data in variant.items():(root/p).write_bytes(data)
    stage.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
