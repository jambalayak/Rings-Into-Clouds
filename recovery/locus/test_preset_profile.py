#!/usr/bin/env python3
"""Exercise production preset controls and prove unchanged Stage 6 audio."""
import sys
from pathlib import Path
import preset_profile as s
import test_drums_profile as d
import test_reverb_opt_profile as opt
def main(root):
    s.verify(root)
    here=Path(__file__).parent/"presets"
    work=root/"build/rs-presets";work.mkdir(parents=True,exist_ok=True)
    v=s.expected(root);b=s.prev.expected(root)
    cases=list(opt.cases())+[("drums-dry",d.drum_case(0,0)),("drums-wet",d.drum_case(25,1)),("both",d.drum_case(25,0,True,False,True,True)),("internal-play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 120"])]
    host=root/s.prev.HOST;original=host.read_bytes()
    try:
        for label,files in (("stage6",b),("presets",v)):
            for p,data in files.items():(root/p).write_bytes(data)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"stage6-{name}").with_suffix(ext).read_bytes()
                bb=(work/f"presets-{name}").with_suffix(ext).read_bytes()
                assert a and a==bb,(name,ext)
        print("PASS 20 exact Stage 6/preset workflow audio and mixer cases")
        src=original.replace(b"static uint32_t host_store_len[FW_STORE_SLOTS];",b"static uint32_t host_store_len[FW_STORE_SLOTS];\nstatic int host_fail_write,host_bad_read;")
        src=src.replace(b"    memcpy(dst, host_store[slot], n);",b"    memcpy(dst, host_store[slot], n);\n    if(host_bad_read&&n){((uint8_t*)dst)[n-1]^=1;host_bad_read=0;}")
        src=src.replace(b"    memcpy(host_store[slot], src, len);",b"    if(host_fail_write==1){host_fail_write=0;return -1;}\n    if(host_fail_write==2){host_fail_write=0;host_bad_read=1;}\n    memcpy(host_store[slot], src, len);")
        src=src.replace(b"static int host_command(char *line)",(here/"host_test.inc").read_bytes()+b"\nstatic int host_command(char *line)").replace(b'    app_init();\n    while',b'    app_init();\n    preset_test();\n    while')
        assert b"preset_test();" in src and b"host_bad_read=1" in src
        host.write_bytes(src)
        d.build(root,root/s.sky.ENGINE,v[s.sky.ENGINE],work)
    finally:
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
