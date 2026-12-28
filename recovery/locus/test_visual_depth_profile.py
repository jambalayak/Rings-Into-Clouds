#!/usr/bin/env python3
"""Actual framebuffer captures and exact before/after audio comparison."""
import os,sys,subprocess
from pathlib import Path
import visual_depth_profile as s
import test_drums_profile as d

def pixels(path):
    hdr,wh,mx,data=path.read_bytes().split(b"\n",3)
    assert (hdr,wh,mx)==(b"P6",b"240 240",b"255") and len(data)==172800
    return data

def press(key):return [f"btn {key}","frames 1",f"btn {key} up","frames 2"]
def main(root):
    s.verify(root)
    work=root/"build/rs-visual-depth";work.mkdir(parents=True,exist_ok=True)
    base=s.prev.expected(root);variant=s.expected(root)
    hit=["master 900","midi 0x90 60 110","frames 5"]
    release=["midi 0x80 60 0","frames 30"]
    cases={}
    for i in range(5):
        cases[f"resonator-{i}"]=press("HOME")+["knob K1 1","frames 2"]*i+hit
    for i in range(4):
        cases[f"living-{i}"]=press("FX")+["knob PRESET 1","frames 2"]+["knob ALGO 1","frames 2"]*i+press("GLO")+hit
    cases["reverb"]=press("FX")*3+["knob K3 100","frames 4"]+hit
    cases["drums"]=press("HOME")*2+["knob ALGO 1","frames 3"]+press("EDIT")+["key 0 down","frames 4","key 0 up","frames 2"]
    cases["lfo"]=press("LFO")
    cases["env"]=press("ENV")
    cases["patchbay"]=press("ARP")
    cases["sky"]=press("FX")
    cases["orbiter"]=press("SEQ")
    captures={}
    try:
        for label,files in (("base",base),("depth",variant)):
            for path,data in files.items():(root/path).write_bytes(data)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,cmd in cases.items():
                stem=work/f"{label}-{name}"
                d.render(root,stem,cmd+[f"screen {stem.with_suffix('.ppm')}"]+release)
                captures[(label,name)]=pixels(stem.with_suffix(".ppm"))
            if label=="depth":
                exe=root/"build/host/sim"
                def capture(name,cmd):
                    path=work/(name+".ppm")
                    subprocess.run([str(exe)],cwd=root,input="\n".join(cmd+[f"screen {path}","quit"])+"\n",text=True,check=True)
                    return pixels(path)
                settled=hit+["midi 0x80 60 0","frames 80"]
                a=capture("settled",settled)
                b=capture("settled-later",settled+["frames 80"])
                c=capture("settled-bank",settled+press("HOME"))
                assert a[144*240*3:]==b[144*240*3:]==c[144*240*3:],"mallet snaps"
                frozen=press("FX")+["knob PRESET 1","frames 2"]+press("GLO")+["frames 12"]+press("REC")+["frames 12"]
                assert capture("frozen",frozen)==capture("frozen-later",frozen+["frames 30"])
                assert len({captures[("depth",f"living-{i}")] for i in range(4)})==4
        for name in cases:
            a=work/f"base-{name}";b=work/f"depth-{name}"
            for ext in (".rings",".mix",".wav",".sky"):
                v=a.with_suffix(ext).read_bytes()
                assert v and v==b.with_suffix(ext).read_bytes(),(name,ext)
            old,new=captures[("base",name)],captures[("depth",name)]
            if name in ("sky","orbiter"):
                assert old==new,name
            elif name.startswith("living"):
                assert old!=new,name
            else:
                assert old[:144*240*3]==new[:144*240*3],name
                assert old[144*240*3:]!=new[144*240*3:],name
        print("PASS exact before/after audio and unchanged control panels; five model and four Sky backgrounds, wet reverb, drums, LFO, ENV, patchbay; stable mallet and freeze")
    finally:
        for path,data in variant.items():(root/path).write_bytes(data)
    s.verify(root)

if __name__=="__main__":main(Path(sys.argv[1]).resolve())
