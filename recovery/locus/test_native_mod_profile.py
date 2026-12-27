#!/usr/bin/env python3
"""Real production audio snapshot comparison with ENV/LFO routes."""
from pathlib import Path
import os,sys
import native_mod_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
import test_sky_profile as st
def main(root):
    s.verify(root)
    base=s.prev.expected(root);v=s.expected(root)
    work=root/"build/rs-native-mod";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    probe=b"""
#include <assert.h>
static void mod_setup(void)
{
    const char* test=getenv("RS_MOD_TEST");
    if(!test)return;
    /* Drain the default config mailbox at the same elapsed time on both
       patched and unpatched variant runs. */
    le_mod_config_t c={0};
    if(!strcmp(test,"empty")){host_frames(1);return;}
    if(strcmp(test,"env")&&strcmp(test,"lfo"))return;
    host_frames(1);
    c.sustain=65535;c.release=120;c.env_mode=0;
    c.count=2;c.route[0]=(le_mod_route_t){8,2,100};
    c.route[1]=c.route[0];
    assert(!le_mod_publish(&c));
    c.count=1;
    if(!strcmp(test,"lfo")){
        c.route[0]=(le_mod_route_t){4,2,100};
        c.lfo[0]=(le_mod_lfo_t){0,0,32767,3,0};
    }
    assert(le_mod_publish(&c));
    assert(!le_mod_publish(&c));
}
"""
    patched=original.replace(b"static int host_command(char *line)",probe+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    mod_setup();\n    while")
    assert b"    mod_setup();" in patched
    cases=[(name,lines) for name,lines,mp in rs.test_cases() if mp and mp[1]==0]
    cases+= [("sky-"+str(m),st.commands(m,True)) for m in range(4)]
    cases+=[("play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 60"]),
            ("drums",["master 800","frames 10","btn EDIT","frames 1","btn EDIT up","frames 2","key 0 down","frames 2","key 0 up","frames 60"])]
    ext=(".rings",".mix",".wav",".sky")
    def equal(a,b):
        return all((work/a).with_suffix(e).read_bytes()==(work/b).with_suffix(e).read_bytes() and (work/a).with_suffix(e).stat().st_size for e in ext)
    saved=os.environ.pop("RS_MOD_TEST",None)
    try:
        for label,files in (("base",base),("variant",v)):
            for p,data in files.items():(root/p).write_bytes(data)
            host.write_bytes(original if label=="base" else patched)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:assert equal("base-"+name,"variant-"+name),name
        print("PASS exact unpatched audio across",len(cases),"Rings, Sky, transport and drum cases")
        # Both runs use one host frame before script start, with an empty or
        # active configuration. Compare same elapsed time, not different traces.
        for mode in ("env","lfo","empty"):
            os.environ["RS_MOD_TEST"]=mode
            for name,lines in cases[:5]:
                d.render(root,work/f"{mode}-{name}",lines)
        for i,(name,_) in enumerate(cases[:5]):
            eq=equal("empty-"+name,"env-"+name)
            assert eq==(i!=3),(name,"ENV allowed only FM Voice",eq)
        assert not equal("empty-"+cases[0][0],"lfo-"+cases[0][0]),"LFO did not affect real modal output"
        print("PASS actual native-source audio: ENV changes FM Voice only; LFO changes Modal")
    finally:
        os.environ.pop("RS_MOD_TEST",None)
        if saved is not None:os.environ["RS_MOD_TEST"]=saved
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
