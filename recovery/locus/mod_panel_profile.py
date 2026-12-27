#!/usr/bin/env python3
"""Functional v1.2 ENV/LFO/patch editing panel for verified native routes.
Provisional text layout using existing low-memory renderer, no extra display buffers.
"""
import argparse
from pathlib import Path
import mod_store_profile as prev
sky=prev.sky
rep=sky.replace
def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    here=Path(__file__).parent/"modulation"
    app=rep(app,"P_REVERB, P_REV_SENDS, P_COUNT","P_REVERB, P_REV_SENDS, P_ENV, P_ENV_CFG, P_LFO1, P_LFO2, P_LFO3, P_LFO4, P_PATCH, P_COUNT")
    app=rep(app,"A_DSEQ_LANE, A_CLOCK };","A_DSEQ_LANE, A_CLOCK, A_EA,A_ED,A_ES,A_ER,A_EMODE,A_LWAVE,A_LRATE,A_LDEPTH,A_LPHASE,A_PSRC,A_PMOD,A_PDEST,A_PAMT };")
    app=rep(app,"    D_KIT, D_VOLUME, D_SEND,\n    PRM_COUNT","    D_KIT, D_VOLUME, D_SEND,\n    M_EA,M_ED,M_ES,M_ER,M_EMODE,M_LWAVE,M_LRATE,M_LDEPTH,M_LPHASE,M_PSRC,M_PMOD,M_PDEST,M_PAMT,\n    PRM_COUNT")
    app=rep(app,"static const prm_t PRM[PRM_COUNT] = {",'''static const char* const N_ENV_MODE[]={"GATE","SHOT","LOOP"};
static const char* const N_LFO_WAVE[]={"SINE","TRI","SAW","SQUARE","S&H"};
static const char* const N_PATCH_SRC[]={"X1","X2","X3","Y","LFO1","LFO2","LFO3","LFO4","ENV"};
static const char* const N_PATCH_MOD[]={"RES","SKY"};
static const prm_t PRM[PRM_COUNT] = {
    [M_EA]={"A ms",B_APP,A_EA,F_INT,0,10000,10,0},
    [M_ED]={"D ms",B_APP,A_ED,F_INT,0,10000,10,0},
    [M_ES]={"S %",B_APP,A_ES,F_INT,0,100,1,0},
    [M_ER]={"R ms",B_APP,A_ER,F_INT,0,10000,10,0},
    [M_EMODE]={"MODE",B_APP,A_EMODE,F_ENUM,0,2,1,N_ENV_MODE},
    [M_LWAVE]={"WAVE",B_APP,A_LWAVE,F_ENUM,0,4,1,N_LFO_WAVE},
    [M_LRATE]={"RATE Hz",B_APP,A_LRATE,F_INT,1,2000,5,0},
    [M_LDEPTH]={"DEPTH %",B_APP,A_LDEPTH,F_INT,0,100,1,0},
    [M_LPHASE]={"PHASE",B_APP,A_LPHASE,F_INT,0,359,5,0},
    [M_PSRC]={"SOURCE",B_APP,A_PSRC,F_ENUM,0,8,1,N_PATCH_SRC},
    [M_PMOD]={"MODULE",B_APP,A_PMOD,F_ENUM,0,1,1,N_PATCH_MOD},
    [M_PDEST]={"DEST",B_APP,A_PDEST,F_INT,0,7,1,0},
    [M_PAMT]={"AMT %",B_APP,A_PAMT,F_INT,-100,100,5,0},''')
    app=rep(app,"    [P_REV_SENDS] = { -1,-1,-1,G_MASTER_AMOUNT,D_SEND,-1,-1 },",'''    [P_REV_SENDS] = { -1,-1,-1,G_MASTER_AMOUNT,D_SEND,-1,-1 },
    [P_ENV] = {-1,-1,-1,M_EA,M_ED,M_ES,M_ER},
    [P_ENV_CFG] = {-1,-1,-1,M_EMODE,-1,-1,-1},
    [P_LFO1] = {-1,-1,-1,M_LWAVE,M_LRATE,M_LDEPTH,M_LPHASE},
    [P_LFO2] = {-1,-1,-1,M_LWAVE,M_LRATE,M_LDEPTH,M_LPHASE},
    [P_LFO3] = {-1,-1,-1,M_LWAVE,M_LRATE,M_LDEPTH,M_LPHASE},
    [P_LFO4] = {-1,-1,-1,M_LWAVE,M_LRATE,M_LDEPTH,M_LPHASE},
    [P_PATCH] = {-1,-1,-1,M_PSRC,M_PMOD,M_PDEST,M_PAMT},''')
    app=rep(app,'"MASTER REV", "REVERB SENDS" };','"MASTER REV", "REVERB SENDS", "ENV", "ENV MODE", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "PATCHBAY" };')
    # Move existing persistent mod state earlier so the parameter functions
    # can access it. No additional config allocation.
    a=app.index(b"/* Project's editable modulation settings.")
    b=app.index(b"/* ---- the project, kept in the store's slot 0 */",a)
    state=app[a:b];app=app[:a]+app[b:]
    app=rep(app,"static ls_pattern_t* ed_pat(void)",state.decode()+(here/"panel_helpers.inc").read_text()+"\nstatic ls_pattern_t* ed_pat(void)")
    app=rep(app,"    case A_MASTER_DECAY: return le_master_decay;",'''    case A_MASTER_DECAY: return le_master_decay;
    case A_EA:return mod_ui.attack;
    case A_ED:return mod_ui.decay;
    case A_ES:return (mod_ui.sustain*100u+32767u)/65535u;
    case A_ER:return mod_ui.release;
    case A_EMODE:return mod_ui.env_mode;
    case A_LWAVE:return mod_ui.lfo[mod_lfo_index()].waveform;
    case A_LRATE:return (mod_ui.lfo[mod_lfo_index()].increment+21475u)/42950u;
    case A_LDEPTH:return (mod_ui.lfo[mod_lfo_index()].depth*100u+16383u)/32767u;
    case A_LPHASE:return (mod_ui.lfo[mod_lfo_index()].offset+5965232u)/11930464u;
    case A_PSRC:return mod_src;
    case A_PMOD:return mod_module;
    case A_PDEST:return mod_dest;
    case A_PAMT:return mod_route_amount();''')
    app=rep(app,"    case A_MASTER_DECAY: le_master_decay = (int16_t)v; break;",'''    case A_MASTER_DECAY: le_master_decay = (int16_t)v; break;
    case A_EA:mod_ui.attack=(uint16_t)v;mod_dirty=1;break;
    case A_ED:mod_ui.decay=(uint16_t)v;mod_dirty=1;break;
    case A_ES:mod_ui.sustain=(uint16_t)((uint32_t)v*65535u/100u);mod_dirty=1;break;
    case A_ER:mod_ui.release=(uint16_t)v;mod_dirty=1;break;
    case A_EMODE:mod_ui.env_mode=(uint8_t)v;mod_dirty=1;break;
    case A_LWAVE:mod_ui.lfo[mod_lfo_index()].waveform=(uint8_t)v;mod_dirty=1;break;
    case A_LRATE:mod_ui.lfo[mod_lfo_index()].increment=(uint32_t)v*42950u;mod_dirty=1;break;
    case A_LDEPTH:mod_ui.lfo[mod_lfo_index()].depth=(uint16_t)((uint32_t)v*32767u/100u);mod_dirty=1;break;
    case A_LPHASE:mod_ui.lfo[mod_lfo_index()].offset=(uint32_t)v*11930464u;mod_dirty=1;break;
    case A_PSRC:mod_src=(uint8_t)v;mod_full=0;break;
    case A_PMOD:if(mod_module!=v){mod_module=(uint8_t)v;mod_dest=0;shown_page=-1;}mod_full=0;break;
    case A_PDEST:mod_dest=(uint8_t)(!mod_module&&v>4?4:v);mod_full=0;break;
    case A_PAMT:mod_route_edit(v);break;''')
    app=rep(app,"    char t[12];\n    switch (p->fmt) {",'''    char t[12];
    if(id==M_LRATE){fmt_fix(b,v,2);return;}
    if(id==M_PDEST){str_cpy(b,mod_module?mod_sky_dest[v]:mod_res_dest[v],16);return;}
    switch (p->fmt) {''')
    # ARP opens patchbay directly from ordinary pages; preserve Orbiter's
    # voltage/control bank when ARP is pressed from Orbiter's Gates page.
    app=rep(app,"page = page == P_CHANCE ? P_ORB_MOD : P_CHANCE;","page = page == P_CHANCE ? P_ORB_MOD : P_PATCH;")
    app=rep(app,"    if (in->pressed & FW_BIT(FW_BTN_GLO)) {",'''    if(in->pressed&FW_BIT(FW_BTN_ENV))page=page==P_ENV?P_ENV_CFG:P_ENV;
    if(in->pressed&FW_BIT(FW_BTN_LFO))page=page>=P_LFO1&&page<P_LFO4?page+1:P_LFO1;
    if (in->pressed & FW_BIT(FW_BTN_GLO)) {''')
    app=rep(app,"    /* EDIT is Sky bypass only on the FX pages; sequencer EDIT stays intact. */","    if(page==P_PATCH&&(in->pressed&FW_BIT(FW_BTN_EDIT)))mod_route_edit(0);\n    /* EDIT is Sky bypass only on the FX pages; sequencer EDIT stays intact. */")
    app=rep(app,"    /* the keys */\n    if (page == P_DRUM_SEQ)","    mod_flush();\n    /* the keys */\n    if (page == P_DRUM_SEQ)")
    app=rep(app,"    fw_led_button(FW_BTN_ARP, page == P_CHANCE || page == P_ORB_MOD);","    fw_led_button(FW_BTN_ARP, page == P_CHANCE || page == P_ORB_MOD || page==P_PATCH);\n    fw_led_button(FW_BTN_ENV,page==P_ENV||page==P_ENV_CFG);\n    fw_led_button(FW_BTN_LFO,page>=P_LFO1&&page<=P_LFO4);")
    app=rep(app,"        if (knob) {\n            const int32_t span","        if (knob && page<P_ENV) {\n            const int32_t span")
    app=rep(app,"static void draw_page(void)",'''static void draw_mod_panel(void)
{
    char v[12];
    cv_begin(240,VIS_H,C_BG);
    if(page==P_PATCH){
        cv_text(8,6,&FONT_S,mod_full?"ROUTES FULL":"EDIT: REMOVE ROUTE",C_WARM);
        cv_text(8,30,&FONT_S,"ROUTES",C_GRAY);fmt_int(v,mod_ui.count);cv_text(100,30,&FONT_S,v,C_WHITE);
        if(mod_src==8&&!mod_module)cv_text(8,55,&FONT_S,le_param[LP_RES_MODEL]==3?"ENV: FM VOICE":"ENV: FM VOICE ONLY",C_COOL);
        else cv_text(8,55,&FONT_S,mod_route_amount()?"CONNECTED":"NO CONNECTION",C_GRAY);
    }else if(page==P_ENV||page==P_ENV_CFG){
        cv_text(8,6,&FONT_S,"KEY GATE / TRIGGER",C_GRAY);
        cv_text(8,30,&FONT_S,N_ENV_MODE[mod_ui.env_mode],C_WHITE);
        cv_text(8,55,&FONT_S,"ARP: PATCH ENV",C_COOL);
    }else{
        cv_text(8,6,&FONT_S,"FREE RUN / BIPOLAR",C_GRAY);
        cv_text(8,30,&FONT_S,"LFO: NEXT OSCILLATOR",C_WHITE);
        cv_text(8,55,&FONT_S,"ARP: PATCH LFO",C_COOL);
    }
    cv_blit(0,VIS_Y);
}
static void draw_page(void)''')
    app=rep(app,"        case P_GLOBAL: case P_REVERB: case P_REV_SENDS: draw_global(); break;","        case P_GLOBAL: case P_REVERB: case P_REV_SENDS: draw_global(); break;\n        case P_ENV: case P_ENV_CFG: case P_LFO1: case P_LFO2: case P_LFO3: case P_LFO4: case P_PATCH: draw_mod_panel(); break;")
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
