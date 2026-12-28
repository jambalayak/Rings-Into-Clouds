#!/usr/bin/env python3
"""Stage 10G: permanent single-screen Resonator controls."""
import argparse
from pathlib import Path
import visual_depth_stage10f as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    app=rep(app,"/* HOME cycles Resonator; SELECT navigates other banks. K1..K4 edit parameters. */","/* Resonator has one fixed bank; SELECT navigates banks elsewhere. */") if b"/* HOME cycles Resonator;" in app else app
    app=rep(app,"return (p==P_RES&&slot==0)||(panel_is_sky(p)&&(slot==3||slot==9));",
            "return (p==P_RES&&slot<3)||(panel_is_sky(p)&&(slot==3||slot==9));")
    app=rep(app,"if(p==P_RES)return 2;","if(p==P_RES)return 1;")
    app=rep(app,"if(p==P_RES){\n        if(bank==0)return slot>=3?(unsigned)slot-2u:0;\n        return bank==1&&slot<3?(unsigned)slot+1u:0;\n    }",
            "if(p==P_RES)return slot>=3?(unsigned)slot-2u:0;")
    app=rep(app,'if(page==P_RES)return panel_bank==0?"SHAPE 1/2":"MODEL 2/2";','if(page==P_RES)return "";')
    app=rep(app,"const int model_select=page==P_RES&&slot==0;","const int model_select=page==P_RES&&slot<3;")
    app=rep(app,"uint16_t val=key?C_WHITE:RS_DIM_TEXT;","uint16_t val=(key||model_select)?C_WHITE:RS_DIM_TEXT;")
    app=rep(app,"rs_fit(12,2,w-14,value,hot?RS_PANEL_CHAMP:text);\n            if(model_select)cv_text(1,2,&FONT_S,\"S\",accent);\n            else if(key)rs_knob_number(1,4,key,accent);",
        """cv_text(1,2,&FONT_S,slot==0?"ALG":"SEL",accent);
            rs_fit(28,2,w-30,value,hot?RS_PANEL_CHAMP:text);""")
    app=rep(app,'}else if(page==P_RES){\n            if(slot==2)l="FREQ";',
        '''}else if(page==P_RES&&slot==2){
            cv_text(1,4,&FONT_S,"OCT +/-",accent);
            rs_fit(57,4,w-59,"FREQ",text);
            rs_fit(1,27,w-2,value,hot?RS_PANEL_CHAMP:val);
        }else if(page==P_RES){''')
    app=rep(app,"/* HOME cycles only the two Resonator banks. */\n                if(page==P_RES){panel_bank^=1;touched=-1;shown_page=-1;}\n                else page=P_RES;",
        "/* HOME always opens the same Resonator screen. */\n                page=P_RES;")
    app=rep(app,"if(page==P_RES&&delta){prm_set(R_MODEL,prm_get(R_MODEL)+delta);touched=0;touched_ms=in->ms;}",
        """if(page==P_RES){
            const int algo=in->knob[FW_KNOB_ALGO];
            if(algo){prm_set(R_MODEL,prm_get(R_MODEL)+algo);touched=0;touched_ms=in->ms;}
            if(delta){prm_set(R_POLY,prm_get(R_POLY)+delta);touched=1;touched_ms=in->ms;}
        }""")
    # Both press and release are handled on Resonator, so a long press
    # never causes a preliminary semitone nudge. Non-Resonator octave
    # shifts and sequencer page switching remain exactly as before.
    app=rep(app,"void app_frame(const fw_input_t* in)",
        """/* 0 idle, 1 down, 2 up, 3 already consumed/cancelled. */
static uint32_t res_oct_start;
static uint8_t res_oct_state;
static void res_octave(const fw_input_t* in,int entering){
    const uint32_t down=FW_BIT(FW_BTN_OCT_DOWN),up=FW_BIT(FW_BTN_OCT_UP);
    const uint32_t mask=down|up,held=in->held&mask,pressed=in->pressed&mask;
    if(entering){res_oct_state=held?3:0;return;}
    if(held==mask){res_oct_state=3;return;}
    if(res_oct_state==3){if(!held)res_oct_state=0;return;}
    if(!res_oct_state){
        if(pressed==down||pressed==up){res_oct_state=pressed==down?1:2;res_oct_start=in->ms;}
        else return;
    }
    if(held&&held!=(res_oct_state==1?down:up)){res_oct_state=3;return;}
    unsigned elapsed=in->ms-res_oct_start;
    if(!held||elapsed>=450u){
        int step=elapsed>=450u?12:1;
        prm_set(R_TUNE,prm_get(R_TUNE)+(res_oct_state==1?-step:step));
        touched=2;touched_ms=in->ms;
        res_oct_state=held?3:0;
    }
}
void app_frame(const fw_input_t* in)""")
    app=rep(app,"    if (in->pressed & FW_BIT(FW_BTN_OCT_DOWN)) {",
        """    if(page==P_RES)res_octave(in,prior_page!=P_RES);
    else {
    res_oct_state=0;
    if (in->pressed & FW_BIT(FW_BTN_OCT_DOWN)) {""")
    # Scope the existing two non-Resonator button handlers, before bank logic.
    app=rep(app,"    /* A bank change never commits a simultaneous parameter delta. */",
        """    }
    /* A bank change never commits a simultaneous parameter delta. */""")
    files[sky.APP]=app
    return files

def verify(root,apply=False):
    if apply:
        prev.prev.prev.verify(root)
        for path,data in expected(root).items():(root/path).write_bytes(data)
    files=expected(root)
    for path,data in files.items():assert (root/path).read_bytes()==data,path
    baseline=prev.expected(root)
    assert set(files)==set(baseline)
    assert all(files[p]==baseline[p] for p in files if p!=sky.APP)
    git=sky.stage1.git;storage=sky.storage;logo=prev.prev.prev.LOGO
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    tracked=set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())
    assert tracked==(set(files)-{logo})|{storage.PATH},tracked
    assert set(git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host").decode().splitlines())<={logo}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true")
    a=p.parse_args();verify(a.root.resolve(),a.apply)
