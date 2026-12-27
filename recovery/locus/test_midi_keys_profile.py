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
    panel=b"""
#include <assert.h>
static void midi_keys_panel_test(void){
    if(!getenv("RS_MIDI_KEYS_TEST"))return;
    midi_ch=0;host_frames(1);
    assert(!rs_midi_keys_gate(&midi_keys));
    host_midi(0x90,60,100);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    host_midi(0x91,60,100);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    host_midi(0x90,60,0);host_frames(1);assert(rs_midi_keys_gate(&midi_keys));
    host_midi(0xb1,123,0);host_frames(1);assert(!rs_midi_keys_gate(&midi_keys));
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
            if label=="variant":
                patched=original.replace(b"static int host_command(char *line)",panel+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    midi_keys_panel_test();\n    while")
                assert b"    midi_keys_panel_test();" in patched
                host.write_bytes(patched)
            else:host.write_bytes(original)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"base-{name}").with_suffix(ext);b=(work/f"variant-{name}").with_suffix(ext)
                assert a.stat().st_size and a.read_bytes()==b.read_bytes(),(name,ext)
        print("PASS exact Stage 8F unpatched audio, including MIDI Note On/Off")
        os.environ["RS_MIDI_KEYS_TEST"]="1"
        subprocess.run([str(root/"build/host/sim")],cwd=root,input="quit\n",text=True,check=True)
    finally:
        os.environ.pop("RS_MIDI_KEYS_TEST",None)
        host.write_bytes(original)
        for p,data in variant.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
