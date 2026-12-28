#!/usr/bin/env python3
"""Stage 9L actual panel, storage, audio and linear master crossfade."""
import os,struct,sys
from pathlib import Path
import wet_dry_profile as s
import test_fx_panel_profile as fx
import test_drums_profile as d

def main(root):
    s.verify(root)
    # Reuse the actual panel controls/9K dry trace/preset and tail regressions.
    fx.s=s
    fx.main(root)
    variant=s.expected(root)
    work=root/"build/rs-wet-dry";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    setup=b"""
static void wet_dry_setup(void) {
    const char* m=getenv("RS_WET_DRY");
    if(m)le_master_mix=atoi(m);
    le_master_amount=getenv("RS_RES_SEND")?1000:0;
    le_drum_send=getenv("RS_DRUM_SEND")?1000:0;
    le_master_decay=1000;
}
"""
    code=original.replace(b"static int host_command(char *line)",setup+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    wet_dry_setup();\n    while")
    assert b"    wet_dry_setup();" in code
    engine=variant[s.sky.ENGINE]
    # Inspect the actual production dry/wet contributions, before the final
    # nonlinear safety limiter (whose output is not a linear crossfade).
    anchor=b"      const float wet_l = rev_io[0][i], wet_r = rev_io[1][i];"
    assert engine.count(anchor)==1
    traced=engine.replace(anchor,anchor+b"""
      static FILE* blend_trace=getenv("RS_BLEND_TRACE")?fopen(getenv("RS_BLEND_TRACE"),"wb"):0;
      if(blend_trace){
        const float values[4]={l,r,wet_l,wet_r};
        fwrite(values,sizeof(float),4,blend_trace);
      }""")
    def press(key):return [f"btn {key}","frames 1",f"btn {key} up","frames 2"]
    lines=["master 800","frames 40","midi 0x90 60 110","frames 12","midi 0x80 60 0","frames 18"]
    drums=press("HOME")*2+["knob ALGO 1","frames 3"]+press("EDIT")+["key 0 down","frames 2","key 0 up","frames 25"]
    try:
        host.write_bytes(code)
        d.build(root,root/s.sky.ENGINE,traced,work)
        for case,rs,ds,cmd in (("res",True,False,lines+drums),("drum",False,True,lines+drums),("both",True,True,lines+drums),("bypass",False,False,lines+drums)):
            vals={}
            for mix in (0,500,1000):
                os.environ["RS_WET_DRY"]=str(mix)
                for key,on in (("RS_RES_SEND",rs),("RS_DRUM_SEND",ds)):
                    if on:os.environ[key]="1"
                    else:os.environ.pop(key,None)
                p=work/f"{case}-{mix}.raw";os.environ["RS_BLEND_TRACE"]=str(p)
                d.render(root,work/f"{case}-{mix}",cmd)
                # Drop startup silence, by which time the smooth gain has
                # reached its exact endpoint. No note is played before this.
                vals[mix]=list(struct.iter_unpack("<ffff",p.read_bytes()))[24000:]
            lo,mid,hi=vals[0],vals[500],vals[1000]
            assert len(lo)==len(mid)==len(hi)>0
            assert any(x[0]!=0 or x[1]!=0 for x in lo)
            assert all(x[2]==x[3]==0 for x in lo)
            if case=="bypass":
                assert lo==mid==hi
                continue
            assert any(x[2]!=0 or x[3]!=0 for x in hi)
            assert all(x[0]==x[1]==0 for x in hi)
            assert all(abs(b[0]-a[0]*0.5)<1e-7 and abs(b[1]-a[1]*0.5)<1e-7 and
                       abs(b[2]-c[2]*0.5)<1e-7 and abs(b[3]-c[3]*0.5)<1e-7
                       for a,b,c in zip(lo,mid,hi)),case
        print("PASS true 0/50/100 linear stereo master crossfade, independent sends, and automatic cold bypass")
    finally:
        for k in ("RS_WET_DRY","RS_RES_SEND","RS_DRUM_SEND","RS_BLEND_TRACE"):os.environ.pop(k,None)
        host.write_bytes(original)
        for p,data in variant.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
