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
def transition_stress():
    # Real K1 model and K2 voice encoders, with MIDI notes held through
    # switches. Walk all directed model pairs at 1, 2, and 4 voices.
    cmd=press("HOME")+["master 900","frames 4"]
    current=0
    for poly in range(3):
        if poly:cmd+=["knob K2 1","frames 4"]
        for start in range(5):
            for end in range(5):
                if start==end:continue
                for dest in (start,end):
                    if dest!=current:
                        step=1 if dest>current else -1
                        for _ in range(abs(dest-current)):
                            cmd += [f"knob K1 {step}","frames 1"]
                        current=dest
                    if dest==start:
                        cmd+=["midi 0x90 60 110","midi 0x90 67 105","frames 3"]
                    else:
                        cmd+=["frames 4","midi 0x80 60 0","midi 0x80 67 0","frames 2"]
    return cmd+["midi 0x90 64 110","frames 10","midi 0x80 64 0","frames 20"]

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
    cases["transition-stress"]=transition_stress()
    captures={}
    try:
        for label,files in (("base",base),("depth",variant)):
            for path,data in files.items():(root/path).write_bytes(data)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,cmd in cases.items():
                stem=work/f"{label}-{name}"
                if name=="transition-stress":
                    env=dict(os.environ,RS_RINGS_TRACE=str(stem.with_suffix(".rings")),
                             RS_MIX_TRACE=str(stem.with_suffix(".mix")),RS_SKY_TRACE=str(stem.with_suffix(".sky")))
                    subprocess.run([str(root/"build/host/sim")],cwd=root,env=env,check=True,timeout=120,
                        input="\n".join(cmd+[f"screen {stem.with_suffix('.ppm')}"]+release+[f"wav {stem.with_suffix('.wav')}","quit"])+"\n",
                        text=True,stdout=subprocess.DEVNULL)
                    assert d.rms(d.mix(stem))>1,"mode switching silenced audio"
                else:
                    d.render(root,stem,cmd+[f"screen {stem.with_suffix('.ppm')}"]+release)
                captures[(label,name)]=pixels(stem.with_suffix(".ppm"))
            if label=="depth":
                exe=root/"build/host/sim"
                def capture(name,cmd):
                    path=work/(name+".ppm")
                    subprocess.run([str(exe)],cwd=root,input="\n".join(cmd+[f"screen {path}","quit"])+"\n",text=True,check=True,timeout=60)
                    return pixels(path)
                settled=hit+["midi 0x80 60 0","frames 80"]
                a=capture("settled",settled)
                b=capture("settled-later",settled+["frames 80"])
                c=capture("settled-bank",settled+press("HOME"))
                assert a[144*240*3:]==b[144*240*3:]==c[144*240*3:],"mallet snaps"
                # A post-strike POSITION turn must reposition the head without
                # a subsequent note, while the vertical endpoint stays fixed.
                right=settled+["knob K4 25","frames 8"]
                left=right+["knob K4 -25","frames 8"]
                r=capture("mallet-right",right)
                l=capture("mallet-left",left)
                assert r[144*240*3:]!=l[144*240*3:],"mallet ignores position after a strike"
                assert l[144*240*3:]==capture("mallet-left-later",left+["frames 80"])[144*240*3:],"mallet snapped after knob turn"
                def px(im,x,y):return tuple(im[(y*240+x)*3:(y*240+x)*3+3])
                def gold(p):return all(abs(a-b)<=8 for a,b in zip(p,(219,200,169)))
                assert gold(px(r,185,179)) and gold(px(l,55,179)),("settled head endpoint",px(r,185,179),px(l,55,179))
                active=capture("mallet-active-right",hit+["knob K4 25","frames 4"])
                assert any(gold(px(active,185,y)) for y in range(179,196)),"mallet ignores position during recoil"
                # Actual physical K1-K4 input, two endpoints, all five models.
                # Compare only the visual tile (not the changed knob/readout).
                # Also compare the corresponding full Living Sky foreground.
                def region(im):return im[144*240*3:]
                def changed(a,b):return sum(a[i:i+3]!=b[i:i+3] for i in range(0,len(a),3))
                def luminance(im):return sum(im[0::3])*3+sum(im[1::3])*6+sum(im[2::3])
                for model in range(5):
                    shape=press("HOME")+["knob K1 1","frames 2"]*model+press("HOME")*2
                    for knob,param in enumerate(("structure","brightness","damp","position"),1):
                        views={}
                        for level,delta in (("min",-25),("max",25)):
                            stem=work/f"reactive-{model}-{param}-{level}"
                            idle=Path(str(stem)+"-idle.ppm")
                            active=Path(str(stem)+"-active.ppm")
                            living=Path(str(stem)+"-living.ppm")
                            cmd=shape+[f"knob K{knob} {delta}","frames 6",f"screen {idle}"]+hit+[f"screen {active}"]+press("GLO")+[f"screen {living}","quit"]
                            subprocess.run([str(exe)],cwd=root,input="\n".join(cmd)+"\n",text=True,check=True,timeout=60,stdout=subprocess.DEVNULL)
                            views[level]=(region(pixels(idle)),region(pixels(active)),pixels(living))
                        low,high=views["min"],views["max"]
                        for index,name in enumerate(("idle","active","living")):
                            n=changed(low[index],high[index])
                            assert n>=18,(model,param,name,n)
                        if param=="brightness":
                            assert all(luminance(high[i])>luminance(low[i]) for i in range(3)),(model,param)
                        print("PASS reactive",model,param,*(changed(low[i],high[i]) for i in range(3)))
                # A fresh strike at full damping must be settled earlier than
                # at zero damping (same frame count, same model, no knob move).
                # Compare with a late reference at each damping endpoint,
                # ignoring the independent modal mallet by using the string model.
                shape=press("HOME")+["knob K1 1","frames 2"]+press("HOME")*2
                for delta,label in ((25,"high"),(-25,"low")):
                    setup=shape+[f"knob K3 {delta}","frames 6"]+hit+["midi 0x80 60 0"]
                    early=region(capture(f"damp-{label}-early",setup+["frames 18"]))
                    late=region(capture(f"damp-{label}-late",setup+["frames 80"]))
                    if delta>0:assert early==late,"high damping did not settle"
                    else:assert early!=late,"low damping stopped too soon"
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
        print("PASS exact before/after audio and unchanged control panels; five model and four Sky backgrounds, wet reverb, drums, LFO, ENV, patchbay; stable live-position mallet, freeze, all 60 directed mode transitions with held notes and 1/2/4 voices")
    finally:
        for path,data in variant.items():(root/path).write_bytes(data)
    s.verify(root)

if __name__=="__main__":main(Path(sys.argv[1]).resolve())
