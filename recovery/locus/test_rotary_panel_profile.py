#!/usr/bin/env python3
"""Real framebuffer geometry, encoder invariance and exact prior audio."""
from pathlib import Path
import subprocess,sys
import rotary_panel_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
import test_sky_profile as st

def read_ppm(path):
    header,wh,maxv,pixels=path.read_bytes().split(b"\n",3)
    assert (header,wh,maxv)==(b"P6",b"240 240",b"255")
    assert len(pixels)==240*240*3
    return pixels

def rgb565(r,g,b):
    return bytes(((r>>3)*255//31,(g>>2)*255//63,(b>>3)*255//31))

def main(root):
    s.verify(root)
    variant=s.expected(root);base=s.prev.expected(root)
    work=root/"build/rs-rotary-panel";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    probe=b"""
#include <assert.h>
static void rotary_check(void){
    if(!getenv("RS_ROTARY_TEST"))return;
    host_frames(2);assert(page==P_RES);
    const int id[4]={R_STRUCT,R_BRIGHT,R_DAMP,R_POS};
    const unsigned knob[4]={FW_KNOB_1,FW_KNOB_2,FW_KNOB_3,FW_KNOB_4};
    for(unsigned i=0;i<4;i++){
        int before=prm_get(id[i]);
        fm1_in.enc_steps[FW_KNOB_MATRIX[knob[i]]]+=before<PRM[id[i]].hi?1:-1;
        host_frames(2);assert(prm_get(id[i])!=before);
    }
    int before=prm_get(R_TUNE);fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_PRESET]]+=before<PRM[R_TUNE].hi?1:-1;
    host_frames(2);assert(prm_get(R_TUNE)!=before);
    host_button(FW_BTN_EDIT,1);host_frames(1);host_button(FW_BTN_EDIT,0);host_frames(1);assert(page==P_DRUM);
    host_button(FW_BTN_FX,1);host_frames(1);host_button(FW_BTN_FX,0);host_frames(1);assert(page==P_LOC_A);
    host_button(FW_BTN_SEQ,1);host_frames(1);host_button(FW_BTN_SEQ,0);host_frames(1);assert(page==P_CHANCE);
    puts("PASS existing rotary encoder assignments, drum/FX/Orbiter navigation");
}
"""
    cases=[(name,lines) for name,lines,mp in rs.test_cases() if mp and mp[1]==0]
    cases += [("sky-"+str(m),st.commands(m,True)) for m in range(4)]
    cases += [("play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 60"]),
              ("drums",["master 800","frames 10","btn EDIT","frames 1","btn EDIT up","frames 2","key 0 down","frames 2","key 0 up","frames 60"]),
              ("midi",["master 800","frames 10","midi 0x90 60 110","frames 6","midi 0x80 60 0","frames 60"])]
    try:
        for label,files in (("base",base),("variant",variant)):
            for path,data in files.items():(root/path).write_bytes(data)
            if label=="variant":
                patched=original.replace(b"static int host_command(char *line)",probe+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    rotary_check();\n    while")
                assert b"    rotary_check();" in patched
                host.write_bytes(patched)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"base-{name}").with_suffix(ext);b=(work/f"variant-{name}").with_suffix(ext)
                assert a.stat().st_size and a.read_bytes()==b.read_bytes(),(name,ext)
        print("PASS exact Stage 8G raw Rings, mixer, audio and Sky traces")
        import os
        env=dict(os.environ,RS_ROTARY_TEST="1")
        exe=root/"build/host/sim"
        subprocess.run([str(exe)],cwd=root,input="quit\n",text=True,check=True,env=env)
        def press(button):return [f"btn {button}","frames 1",f"btn {button} up","frames 2"]
        def capture(name,cmd):
            path=work/(name+".ppm")
            subprocess.run([str(exe)],cwd=root,input="\n".join(["frames 3"]+cmd+[f"screen {path}","quit"])+"\n",text=True,check=True)
            return read_ppm(path)
        def pixel(p,x,y):return p[(y*240+x)*3:(y*240+x)*3+3]
        cap=rgb565(37,62,68)
        resonator=capture("resonator",[])
        for x,y in ((27,69),(147,69),(15,119),(95,119),(175,119)):
            assert pixel(resonator,x,y)==cap,(x,y,pixel(resonator,x,y),cap)
        changed=capture("resonator-adjusted",["knob K1 6","frames 3"])
        assert changed!=resonator
        # The same physical dial cap remains at the same point after turning.
        assert pixel(changed,147,69)==cap
        for name,commands in (("sky",press("FX")),("orbiter",press("SEQ")),
                              ("drums",press("EDIT")),("lfo",press("LFO")),
                              ("env",press("ENV")),("reverb",press("FX")*3),
                              ("patchbay",press("ARP"))):
            image=capture(name,commands)
            x,y=(97,115) if name=="drums" else (30,56)
            assert pixel(image,x,y)==cap,(name,pixel(image,x,y),cap)
        print("PASS actual 240x240 framebuffer rotary centers, fixed geometry and changed indicator")
    finally:
        host.write_bytes(original)
        for path,data in variant.items():(root/path).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
