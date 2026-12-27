#!/usr/bin/env python3
"""Execute physical page/control tests using the actual simulator firmware."""
from pathlib import Path
import sys
import design_fx_profile as s
import test_drums_profile as d
def main(root):
    s.verify(root)
    v=s.expected(root); b=s.prev.expected(root)
    assert set(v)==set(b)
    assert all(v[p]==b[p] for p in v if p!=s.sky.APP), "non-panel change"
    work=root/"build/rs-design-fx";work.mkdir(parents=True,exist_ok=True)
    host=root/s.prev.prev.HOST;original=host.read_bytes()
    # Page entry/wrap, real encoders, independent sends, bypass isolation,
    # global clock, SEQ and project behavior.
    probe=b"""
#include <assert.h>
static void fx_press(unsigned b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void fx_knob(unsigned k,int delta){fm1_in.enc_steps[FW_KNOB_MATRIX[k]]+=delta;host_frames(2);}
static void design_fx_test(void)
{
    fx_press(FW_BTN_HOME);
    int enable=le_master_enabled,decay=le_master_decay,monitor=le_rev_monitor;
    int rs=le_master_amount,ds=le_drum_send,sky_on=le_sky_enabled;
    fx_press(FW_BTN_FX);assert(page==P_LOC_A);
    fx_press(FW_BTN_FX);assert(page==P_LOC_B);
    fx_press(FW_BTN_FX);assert(page==P_REVERB);
    assert(le_master_enabled==enable&&le_master_decay==decay&&le_master_amount==rs&&le_drum_send==ds);
    fx_knob(FW_KNOB_1,enable?-1:1);assert(le_master_enabled!=enable);
    fx_knob(FW_KNOB_2,decay==1000?-1:1);assert(le_master_decay!=decay);
    fx_knob(FW_KNOB_3,monitor==2?-1:1);assert(le_rev_monitor!=monitor);
    fx_press(FW_BTN_EDIT);assert(le_sky_enabled==sky_on);
    fx_press(FW_BTN_FX);assert(page==P_REV_SENDS);
    fx_knob(FW_KNOB_1,rs==1000?-1:1);assert(le_master_amount!=rs&&le_drum_send==ds);
    rs=le_master_amount;
    fx_knob(FW_KNOB_2,ds==1000?-1:1);assert(le_drum_send!=ds&&le_master_amount==rs);
    fx_press(FW_BTN_FX);assert(page==P_LOC_A);
    fx_press(FW_BTN_EDIT);assert(le_sky_enabled!=sky_on);
    fx_press(FW_BTN_HOME);assert(page==P_RES);
    fx_press(FW_BTN_GLO);fx_press(FW_BTN_GLO);assert(page==P_GLOBAL);
    int clk=ls_clock_mode;
    fx_knob(FW_KNOB_3,clk==2?-1:1);assert(ls_clock_mode!=clk);
    assert(le_master_amount==rs);
    fx_press(FW_BTN_SEQ);assert(page==P_CHANCE);
    fx_press(FW_BTN_SAVE);assert(page==P_PROJECT);
    puts("PASS FX four pages, actual encoder routing, independent sends, Sky bypass, clock, SEQ and SAVE");
}
"""
    try:
        src=original.replace(b"static int host_command(char *line)",probe+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    design_fx_test();\n    while")
        assert b"    design_fx_test();" in src
        host.write_bytes(src)
        d.build(root,root/s.sky.ENGINE,v[s.sky.ENGINE],work)
    finally:
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
