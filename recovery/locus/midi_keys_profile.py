#!/usr/bin/env python3
"""Stage 8G: add external MIDI gate ownership to existing KEY modulation source."""
import argparse
from pathlib import Path
import lfo_sync_profile as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    core=(Path(__file__).parent/"modulation/midi_keys.h").read_text()
    app=rep(app,"static void midi_in(void)\n{\n    fw_midi_t m;",
        core+"""
static rs_midi_keys_t midi_keys;
static uint8_t midi_keys_channel;
static unsigned midi_in(void)
{
    unsigned onset=0;
    if(midi_keys_channel!=(unsigned)midi_ch){
        rs_midi_keys_clear(&midi_keys);
        midi_keys_channel=(uint8_t)midi_ch;
    }
    fw_midi_t m;""")
    app=rep(app,"        if (type == 0x90u && m.d2)\n",
        "        onset|=rs_midi_keys_event(&midi_keys,m.cable,m.status,m.d1,m.d2);\n        if (type == 0x90u && m.d2)\n")
    app=rep(app,"            ls_param[LS_PATTERN] = (int16_t)(m.d1 & (LS_PATTERNS - 1));\n    }\n}",
        "            ls_param[LS_PATTERN] = (int16_t)(m.d1 & (LS_PATTERNS - 1));\n    }\n    return onset;\n}")
    app=rep(app,"    midi_in();\n","    const unsigned midi_onset=midi_in();\n")
    app=rep(app,"    le_mod_keys(musical_keys&&in->keys,musical_keys&&in->keys_pressed);",
        "    le_mod_keys((musical_keys&&in->keys)||rs_midi_keys_gate(&midi_keys),\n                (musical_keys&&in->keys_pressed)||midi_onset);")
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
