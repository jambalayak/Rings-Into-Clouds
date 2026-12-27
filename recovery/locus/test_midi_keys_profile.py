#!/usr/bin/env python3
"""Exercise the actual MIDI loop and compare unpatched Stage 8F audio."""
from pathlib import Path
import os,sys,subprocess,tempfile
import midi_keys_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
import test_sky_profile as st

def main(root):
    s.verify(root)
    variant=s.expected(root);base=s.prev.expected(root)
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/"keys"
        subprocess.run([os.environ.get("CC","cc"),"-std=c11","-O2","-g","-Wall","-Wextra","-Werror","-fsanitize=address,undefined","-fno-sanitize-recover=all",str(Path(__file__).parent/"modulation/test_midi_keys.c"),"-o",str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
    work=root/"build/rs-midi-keys";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    setup=b"""
#include <assert.h>
static void midi_mod_setup(void){
    const char* mode=getenv("RS_MIDI_MOD_TEST");
    if(!mode)return;
    host_frames(1);
    le_param[LP_RES_MODEL]=atoi(getenv("RS_MIDI_MODEL"));
    le_mod_config_t c={0};
    c.count=1;
    if(!strcmp(mode,"env")){
        c.route[0]=(le_mod_route_t){8,2,100};
        c.sustain=65535;c.release=100;
    }else{
        c.route[0]=(le_mod_route_t){4,2,100};
        c.lfo[0]=(le_mod_lfo_t){17180000u,0,32767,2,32};
    }
    assert(le_mod_publish(&c));
}
"""
    panel=b"""
#include <assert.h>
extern uint32_t rs_test_key_snapshot(void);
static void midi_keys_panel_test(void){
    if(!getenv("RS_MIDI_KEYS_TEST"))return;
    midi_ch=0;host_frames(1);
    assert(!rs_midi_keys_gate(&midi_keys));
    uint32_t initial=rs_test_key_snapshot();
    host_midi(0x90,60,100);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    uint32_t one=rs_test_key_snapshot();assert((one&1u)&&(one>>1)!=(initial>>1));
    host_midi(0x90,60,100);host_frames(1);assert((rs_test_key_snapshot()>>1)!=(one>>1));
    host_midi(0x91,60,100);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    host_midi(0x90,60,0);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    host_key(0,1);host_frames(1);
    host_midi(0xb1,123,0);host_frames(1);assert(!rs_midi_keys_gate(&midi_keys));
    assert(rs_test_key_snapshot()&1u);
    host_key(0,0);host_frames(1);assert(!(rs_test_key_snapshot()&1u));
    midi_ch=1;host_frames(1);
    host_midi(0x91,60,100);host_frames(1);assert(!rs_midi_keys_gate(&midi_keys));
    host_midi(0x90,60,100);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    midi_ch=2;host_frames(1);assert(!rs_midi_keys_gate(&midi_keys));
    host_midi(0x91,127,100);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    host_midi(0x81,127,0);host_frames(1);assert(!rs_midi_keys_gate(&midi_keys));
    puts("PASS actual MIDI input ownership, zero-velocity off, channel filtering/change, all-notes-off");
}
"""
    cases=[(name,lines) for name,lines,mp in rs.test_cases() if mp and mp[1]==0]
    cases += [("sky-"+str(m),st.commands(m,True)) for m in range(4)]
    cases += [("play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 60"]),
              ("drums",["master 800","frames 10","btn EDIT","frames 1","btn EDIT up","frames 2","key 0 down","frames 2","key 0 up","frames 60"]),
              ("midi",["master 800","frames 10","midi 0x90 60 110","frames 6","midi 0x90 64 90","frames 4","midi 0x80 60 0","frames 6","midi 0x90 64 0","frames 60"])]
    try:
        for label,files in (("base",base),("variant",variant)):
            for p,data in files.items():(root/p).write_bytes(data)
            extra=panel if label=="variant" else b""
            call=b"    midi_keys_panel_test();\n" if extra else b""
            patched=original.replace(b"static int host_command(char *line)",setup+extra+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    midi_mod_setup();\n"+call+b"    while")
            assert b"    midi_mod_setup();" in patched
            host.write_bytes(patched)
            engine=files[s.sky.ENGINE]
            if label=="variant":
                # Same translation unit as the production mailbox, test only.
                engine+=b'\nextern "C" uint32_t rs_test_key_snapshot(void){return rs_mod_key_event;}\n'
            d.build(root,root/s.sky.ENGINE,engine,work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
            commands=cases[-1][1]
            for mode,models in (("env",range(5)),("lfo",(0,))):
                os.environ["RS_MIDI_MOD_TEST"]=mode
                for model in models:
                    os.environ["RS_MIDI_MODEL"]=str(model)
                    d.render(root,work/f"{label}-{mode}-{model}",commands)
                os.environ.pop("RS_MIDI_MOD_TEST")
                os.environ.pop("RS_MIDI_MODEL")
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"base-{name}").with_suffix(ext);b=(work/f"variant-{name}").with_suffix(ext)
                assert a.stat().st_size and a.read_bytes()==b.read_bytes(),(name,ext)
        print("PASS exact Stage 8F unpatched audio, including MIDI Note On/Off")
        for mode,models in (("env",range(5)),("lfo",(0,))):
            for model in models:
                a=(work/f"base-{mode}-{model}").with_suffix(".rings")
                b=(work/f"variant-{mode}-{model}").with_suffix(".rings")
                assert a.stat().st_size and (a.read_bytes()!=b.read_bytes())==(mode=="lfo" or model==3),(mode,model)
        print("PASS MIDI ENV changes FM Voice only; MIDI KEY LFO reset changes actual Resonator audio")
        os.environ["RS_MIDI_KEYS_TEST"]="1"
        subprocess.run([str(root/"build/host/sim")],cwd=root,input="quit\n",text=True,check=True)
    finally:
        os.environ.pop("RS_MIDI_KEYS_TEST",None)
        os.environ.pop("RS_MIDI_MOD_TEST",None)
        os.environ.pop("RS_MIDI_MODEL",None)
        host.write_bytes(original)
        for p,data in variant.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
