#!/usr/bin/env python3
"""Stage 9A: original-layout-inspired Resonator and numbered rotary controls."""
import argparse
from pathlib import Path
import midi_keys_profile as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    for old,new in (
        ("#define C_BG RGB(10, 10, 10)","#define C_BG RGB(8, 21, 25)"),
        ("#define C_LINE RGB(34, 34, 38)","#define C_LINE RGB(31, 53, 59)"),
        ("#define C_WARM RGB(255, 115, 0)","#define C_WARM RGB(91, 205, 180)"),
        ("#define C_WARM_DIM RGB(110, 50, 0)","#define C_WARM_DIM RGB(36, 84, 78)"),
        ("#define C_BAND RGB(38, 22, 8)","#define C_BAND RGB(23, 47, 55)"),
        ("#define C_COOL RGB(80, 170, 255)","#define C_COOL RGB(178, 162, 226)"),
        ("#define C_COOL_DIM RGB(30, 64, 110)","#define C_COOL_DIM RGB(65, 61, 103)"),
    ):
        app=rep(app,old,new)
    a=app.index(b"/* slot 0..2");b=app.index(b"static void draw_slots(void)",a)
    app=app[:a]+(Path(__file__).parent/"ui/rotary_panel.inc").read_bytes()+b"\n"+app[b:]
    files[sky.APP]=app
    return files

def verify(root,apply=False):
    if apply:
        prev.verify(root)
        for p,data in expected(root).items():(root/p).write_bytes(data)
    for p,data in expected(root).items():assert (root/p).read_bytes()==data,p
    storage=sky.storage;git=sky.stage1.git
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    assert set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())==set(expected(root))|{storage.PATH}
    assert not git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host")
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true");a=p.parse_args();verify(a.root.resolve(),a.apply)
