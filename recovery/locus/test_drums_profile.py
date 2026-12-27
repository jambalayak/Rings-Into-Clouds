#!/usr/bin/env python3
"""Execute Stage 4 production controls, mixer, and cold drum-only reverb."""
from pathlib import Path
import math, os, struct, subprocess, sys
import drums_profile as drums
import master_reverb_profile as master
import test_reverb_opt_profile as opt
import test_sky_profile as skytest

def build(root, engine, src, work):
    engine.write_bytes(skytest.trace_source(src))
    script=work/"build.sim"
    script.write_text("frames 1\n")
    subprocess.run([sys.executable,"tools/sim.py",str(script)],cwd=root,check=True)

def render(root, stem, lines):
    env=dict(os.environ,RS_RINGS_TRACE=str(stem.with_suffix(".rings")),
             RS_MIX_TRACE=str(stem.with_suffix(".mix")),RS_SKY_TRACE=str(stem.with_suffix(".sky")))
    subprocess.run([str(root/"build/host/sim")],cwd=root,env=env,check=True,
        input="\n".join(lines+[f"wav {stem.with_suffix('.wav')}","quit"])+"\n",text=True,
        stdout=subprocess.DEVNULL)
    return stem

def mix(stem):
    return [v[:2] for v in struct.iter_unpack("<hhhh",stem.with_suffix(".mix").read_bytes())]
def rms(samples):
    return math.sqrt(sum(l*l+r*r for l,r in samples)/max(1,2*len(samples)))
def drum_case(send, monitor, hit=True, sky=False, rev=True, both=False, kit_steps=()):
    # GLOBAL: with Resonator send zero, reverb is driven ONLY by the drum bus.
    lines=["master 800","frames 10","btn GLO","frames 1","btn GLO up","frames 2",
           "btn GLO","frames 1","btn GLO up","frames 2","knob PRESET 25"]
    if rev: lines+=["knob SELECT 1"]
    if monitor: lines+=[f"knob K4 {monitor}"]
    lines+=["frames 5","btn HOME","frames 1","btn HOME up","frames 2",
            "btn EDIT","frames 1","btn EDIT up","frames 2"]
    for delta in kit_steps:
        if delta: lines+=[f"knob SELECT {delta}"]
        lines+=["frames 2"]
    if send: lines+=[f"knob PRESET {send}"]
    lines+=["frames 20"]
    # Same elapsed time for no-hit and hit runs; all eight white-key lanes.
    for key in (0,2,4,6,7,9,11,12):
        if hit: lines+=[f"key {key} down"]
        lines+=["frames 1"]
        if hit: lines+=[f"key {key} up"]
        lines+=["frames 2"]
    if both:
        lines+=["btn HOME","frames 1","btn HOME up","frames 2",
                "key 7 down","frames 3","key 7 up"]
    if sky:
        lines+=["btn FX","frames 1","btn FX up","frames 2",
                "btn EDIT","frames 1","btn EDIT up","frames 2"]
    lines+=["frames 120"]
    return lines

def main(root):
    drums.verify(root)
    work=root/"build/rs-drums"
    work.mkdir(parents=True,exist_ok=True)
    engine=root/drums.sky.ENGINE
    app=root/drums.sky.APP
    header=root/drums.sky.HEADER
    variant=drums.expected(root); baseline=master.expected(root)
    try:
        # Compare all prior V4 cases in fresh processes, including raw Rings,
        # real stereo output and Sky's actual internal render trace.
        for label,files in (("v4",baseline),("stage4",variant)):
            for p in (drums.sky.APP,drums.sky.HEADER): (root/p).write_bytes(files[p])
            build(root,engine,files[drums.sky.ENGINE],work)
            for name,lines in opt.cases():
                render(root,work/f"{label}-{name}",lines)
        for name,_ in opt.cases():
            for suffix in (".rings",".mix",".wav",".sky"):
                a=(work/f"v4-{name}").with_suffix(suffix).read_bytes()
                b=(work/f"stage4-{name}").with_suffix(suffix).read_bytes()
                assert a and a==b,(name,suffix)
        results={}
        for name,opts in {
            "silence":(0,0,False), "dry":(0,0), "wet-zero":(0,1),
            "wet-full":(25,1), "wet-bypassed":(25,1,True,False,False),
            "mix-full":(25,0), "cut":(25,2), "sky":(0,0,True,True),
            "both":(25,0,True,False,True,True),
        }.items():
            results[name]=render(root,work/name,drum_case(*opts))
        for name in ("silence","wet-zero","wet-bypassed","cut"):
            pcm=mix(results[name]); assert all(l==r==0 for l,r in pcm),(name,rms(pcm),max(max(abs(l),abs(r)) for l,r in pcm))
        dry=mix(results["dry"]); wet=mix(results["wet-full"])
        print(f"dry RMS {rms(dry):.2f}, wet RMS {rms(wet):.2f}, tail RMS {rms(wet[-48000:-24000]):.2f}")
        assert rms(dry)>100 and rms(wet)>20,(rms(dry),rms(wet))
        assert rms(wet[-48000:-24000])>0.1,"missing reverb tail"
        assert any(l!=r for l,r in wet),"master return not stereo"
        assert results["dry"].with_suffix(".rings").read_bytes()==results["silence"].with_suffix(".rings").read_bytes()
        assert results["dry"].with_suffix(".sky").read_bytes()==results["silence"].with_suffix(".sky").read_bytes()
        # Same drum audio irrespective of Sky toggle; allow extra silent
        # control frames at the end, compare all shared samples.
        sk=mix(results["sky"])
        assert sk[:len(dry)]==dry[:len(sk)],"drums changed by Sky"
        both=mix(results["both"])
        assert rms(both)>20 and results["both"].with_suffix(".rings").read_bytes()!=results["mix-full"].with_suffix(".rings").read_bytes()
        for name in ("dry","wet-full","mix-full","both"):
            pcm=mix(results[name]); peak=max(max(abs(l),abs(r)) for l,r in pcm)
            assert peak<32767,(name,peak)
            print(f"{name}: stereo RMS {rms(pcm):.2f}, peak {peak}")
        # Two equal-duration knob actions verify both endpoints, middle kit,
        # and clamp behaviour with audio from the actual production mixer.
        kits={}
        for label, steps in (("std",(0,0)),("80",(1,0)),("perc",(1,1)),
                             ("upper",(25,0)),("lower",(25,-25))):
            kits[label]=mix(render(root,work/("kit-"+label),drum_case(0,0,kit_steps=steps)))
            assert rms(kits[label])>20,label
        assert kits["perc"]==kits["upper"],"upper clamp must select Perc"
        assert kits["std"]==kits["lower"],"lower clamp must select Standard"
        assert kits["std"]!=kits["80"] and kits["80"]!=kits["perc"] and kits["std"]!=kits["perc"]
        print("PASS: Standard, 80, Perc production selection and endpoint clamps")
        print("PASS: 16 exact inactive-drum V4 cases, drum-only dry/wet/bypass/cut, tail, Sky isolation and both tracks")
    finally:
        for p,data in variant.items(): (root/p).write_bytes(data)
    drums.verify(root)

if __name__=="__main__": main(Path(sys.argv[1]).resolve())
