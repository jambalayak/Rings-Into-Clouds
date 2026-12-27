#!/usr/bin/env python3
"""Physical controls for ENV, four LFOs, signed patch edit and preset recall."""
from pathlib import Path
import sys
import mod_panel_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
def main(root):
    s.verify(root)
    v=s.expected(root);b=s.prev.expected(root)
    work=root/"build/rs-mod-panel";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    probe=b"""
#include <assert.h>
static void mp_press(unsigned b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void mp_knob(unsigned k,int delta){fm1_in.enc_steps[FW_KNOB_MATRIX[k]]+=delta;host_frames(2);}
static void mod_panel_test(void)
{
    assert(!mod_ui.count);
    mp_press(FW_BTN_ENV);assert(page==P_ENV);
    unsigned a=mod_ui.attack,d=mod_ui.decay,r=mod_ui.release,u=mod_ui.sustain;
    mp_knob(FW_KNOB_1,1);mp_knob(FW_KNOB_2,1);mp_knob(FW_KNOB_3,1);mp_knob(FW_KNOB_4,1);
    assert(mod_ui.attack==a+10&&mod_ui.decay==d+10&&mod_ui.release==r+10&&mod_ui.sustain>u);
    mp_press(FW_BTN_ENV);assert(page==P_ENV_CFG);mp_knob(FW_KNOB_1,2);assert(mod_ui.env_mode==2);
    mp_press(FW_BTN_LFO);assert(page==P_LFO1);
    uint32_t rate=mod_ui.lfo[0].increment;uint16_t depth=mod_ui.lfo[0].depth;
    mp_knob(FW_KNOB_1,1);mp_knob(FW_KNOB_2,1);mp_knob(FW_KNOB_3,-1);mp_knob(FW_KNOB_4,1);
    assert(mod_ui.lfo[0].waveform==1&&mod_ui.lfo[0].increment>rate&&mod_ui.lfo[0].depth<depth&&mod_ui.lfo[0].offset!=0);
    le_mod_lfo_t first=mod_ui.lfo[0];
    mp_press(FW_BTN_LFO);assert(page==P_LFO2);
    mp_press(FW_BTN_LFO);assert(page==P_LFO3);
    mp_knob(FW_KNOB_1,2);
    assert(mod_ui.lfo[2].waveform==2&&!memcmp(&first,&mod_ui.lfo[0],sizeof first));
    mp_press(FW_BTN_LFO);assert(page==P_LFO4);
    mp_press(FW_BTN_LFO);assert(page==P_LFO1);
    mp_press(FW_BTN_ARP);assert(page==P_PATCH);
    for(int i=0;i<8;i++)mp_knob(FW_KNOB_1,1);
    assert(mod_src==8&&mod_module==0);
    mp_knob(FW_KNOB_3,2);mp_knob(FW_KNOB_4,2);
    assert(mod_ui.count==1&&mod_ui.route[0].source==8&&mod_ui.route[0].destination==2&&mod_route_amount()==10);
    mp_knob(FW_KNOB_2,1);assert(mod_module==1&&mod_dest==0);
    mp_knob(FW_KNOB_3,2);mp_knob(FW_KNOB_4,-1);
    assert(mod_ui.count==2&&mod_ui.route[1].destination==7&&mod_route_amount()==-5);
    mp_knob(FW_KNOB_2,-1);mp_knob(FW_KNOB_3,2);assert(mod_route_amount()==10);
    mp_press(FW_BTN_EDIT);assert(mod_ui.count==1&&!mod_route_amount());
    mp_knob(FW_KNOB_4,1);assert(mod_ui.count==2&&mod_route_amount()==5);
    assert(le_mod_valid(&mod_ui));
    le_mod_config_t saved=mod_ui;
    mp_press(FW_BTN_SAVE);assert(page==P_PROJECT);
    mp_press(FW_BTN_SAVE);assert(project_result==1&&project_active==0);
    mp_press(FW_BTN_HOME);mp_press(FW_BTN_ARP);assert(page==P_PATCH);
    mp_press(FW_BTN_EDIT);assert(mod_ui.count==1);
    mp_press(FW_BTN_SAVE);mp_press(FW_BTN_EDIT);
    assert(project_result==2&&mod_ui.count==2&&!memcmp(&saved,&mod_ui,sizeof saved));
    mod_defaults(&mod_ui);project_active=-1;project_epoch=0;project_load();
    assert(project_active==0&&mod_ui.count==2&&!memcmp(&saved,&mod_ui,sizeof saved));
    mp_press(FW_BTN_HOME);mp_press(FW_BTN_SEQ);assert(page==P_CHANCE);
    mp_press(FW_BTN_ARP);assert(page==P_ORB_MOD);
    mp_press(FW_BTN_SEQ);assert(page==P_SEQ);
    puts("PASS physical ENV and four LFO pages, signed patch add/remove, save/recall/restart and Orbiter-first SEQ");
}
"""
    try:
        cases=[(name,lines) for name,lines,mp in rs.test_cases() if mp and mp[1]==0]
        for label,files in (("base",b),("panel",v)):
            for p,data in files.items():(root/p).write_bytes(data)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"base-{name}").with_suffix(ext).read_bytes()
                z=(work/f"panel-{name}").with_suffix(ext).read_bytes()
                assert a and a==z,(name,ext)
        print("PASS exact unpatched five-model audio after panel integration")
        src=original.replace(b"static int host_command(char *line)",probe+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    mod_panel_test();\n    while")
        assert b"mod_panel_test();" in src
        host.write_bytes(src)
        d.build(root,root/s.sky.ENGINE,v[s.sky.ENGINE],work)
    finally:
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
