#!/usr/bin/env python3
"""Exercise native sequencer clock and production project UI storage in host sim."""
import os,sys,subprocess,tempfile
from pathlib import Path
import stage6_profile as s
import test_drums_profile as d
import test_reverb_opt_profile as opt

def main(root):
    s.verify(root)
    here=Path(__file__).parent/"stage6"
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp);(p/"fw.h").write_text('#define FW_FS_HZ 48000\n#define FW_POOL\n#define RING_PUBLISH() __asm__ volatile("" ::: "memory")\n')
        for test in (here/"test_clock.c",here.parent/"orbiter/test_sequence.c"):
            subprocess.run([os.environ.get("CC","cc"),"-O2","-g","-fsanitize=address,undefined","-fno-sanitize-recover=all","-I"+tmp,"-I"+str((root/s.prev.SEQ).parent),str(root/s.prev.SEQ),str(test),"-o",str(p/"test")],check=True)
            subprocess.run([str(p/"test")],check=True)
    work=root/"build/rs-stage6";work.mkdir(parents=True,exist_ok=True)
    v=s.expected(root);b=s.prev.expected(root)
    cases=list(opt.cases())+[("drums-dry",d.drum_case(0,0)),("drums-wet",d.drum_case(25,1)),("both",d.drum_case(25,0,True,False,True,True)),("internal-play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 120"])]
    host=root/s.HOST;original=host.read_bytes()
    try:
        for label,files in (("stage5",b),("stage6",v)):
            for p,data in files.items():(root/p).write_bytes(data)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"stage5-{name}").with_suffix(ext).read_bytes()
                b=(work/f"stage6-{name}").with_suffix(ext).read_bytes()
                assert a and a==b,(name,ext)
        print("PASS 20 exact Stage 5/6 audio cases including internal PLAY")
        host.write_bytes(original.replace(b"static int host_command(char *line)",(here/"host_test.inc").read_bytes()+b"\nstatic int host_command(char *line)").replace(b'    app_init();\n    while',b'    app_init();\n    stage6_test();\n    while'))
        d.build(root,root/s.sky.ENGINE,v[s.sky.ENGINE],work)
    finally:
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
