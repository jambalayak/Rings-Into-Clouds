#!/usr/bin/env python3
"""Stage 7A: group the existing Sky and master reverb controls under FX.
No DSP, transport, project format or effect parameter changes.
"""
import argparse
from pathlib import Path
import preset_profile as prev
sky=prev.sky
rep=sky.replace
def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    app=rep(app,"P_DRUM_SEQ, P_PROJECT, P_COUNT","P_DRUM_SEQ, P_PROJECT, P_REVERB, P_REV_SENDS, P_COUNT")
    app=rep(app,'"ORB CONTROL", "DRUM SEQ", "PROJECT" };','"ORB CONTROL", "DRUM SEQ", "PROJECT", "MASTER REV", "REVERB SENDS" };')
    app=rep(app,"[P_GLOBAL] = { G_MASTER_ENABLE, G_MASTER_AMOUNT, G_MASTER_DECAY, G_MIDI, G_KEYS_GRAIN, G_CLOCK, G_REV_MON }","[P_GLOBAL] = { -1, -1, -1, G_MIDI, G_KEYS_GRAIN, G_CLOCK, -1 }")
    app=rep(app,"    [P_PROJECT] = { -1,-1,-1,-1,-1,-1,-1 },","    [P_PROJECT] = { -1,-1,-1,-1,-1,-1,-1 },\n    [P_REVERB] = { -1,-1,-1,G_MASTER_ENABLE,G_MASTER_DECAY,G_REV_MON,-1 },\n    [P_REV_SENDS] = { -1,-1,-1,G_MASTER_AMOUNT,D_SEND,-1,-1 },")
    app=rep(app,'[G_MASTER_AMOUNT] = { "REV SEND"','[G_MASTER_AMOUNT] = { "RES SEND"')
    app=rep(app,'[D_SEND] = { "REV SEND"','[D_SEND] = { "DRUM SEND"')
    app=rep(app,"else if (PAGE_OF[i] == P_LOC_A && (page == P_LOC_A || page == P_LOC_B))\n                page = page == P_LOC_A ? P_LOC_B : P_LOC_A;","else if (PAGE_OF[i] == P_LOC_A)\n                page = page == P_LOC_A ? P_LOC_B : page == P_LOC_B ? P_REVERB :\n                       page == P_REVERB ? P_REV_SENDS : P_LOC_A;")
    app=rep(app,"fw_led_button(FW_BTN_FX, page == P_LOC_A || page == P_LOC_B);","fw_led_button(FW_BTN_FX, page == P_LOC_A || page == P_LOC_B || page == P_REVERB || page == P_REV_SENDS);")
    # Reuse existing bounded diagnostic view; no new buffers or audio work.
    app=rep(app,"case P_GLOBAL: draw_global(); break;","case P_GLOBAL: case P_REVERB: case P_REV_SENDS: draw_global(); break;")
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
