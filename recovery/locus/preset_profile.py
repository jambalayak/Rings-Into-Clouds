#!/usr/bin/env python3
"""Preset workflow refinement; retain the Stage 6 storage format and all DSP."""
import argparse
from pathlib import Path
import stage6_profile as prev
sky=prev.sky
rep=sky.replace
def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    app=rep(app,"static int project_slot, project_action, project_result;","static int project_slot, project_action, project_result;\nstatic int project_active=-1;\nstatic unsigned project_occupied;")
    a=app.index(b"static int write_bank(")
    b=app.index(b"static int project_save(",a)
    app=app[:a]+b'''/* Read actual flash, rather than infer occupancy from the selected slot. */
static void project_scan(void)
{
    project_occupied=0;
    for(unsigned n=0;n<2;n++){read_bank(n);project_occupied|=(unsigned)bank.valid<<(2u*n);}
}
static uint32_t project_fingerprint(void)
{
    const uint8_t* p=(const uint8_t*)&bank;
    uint32_t h=2166136261u;
    for(unsigned i=0;i<sizeof bank;i++)h=(h^p[i])*16777619u;
    return h;
}
static int write_bank(unsigned n,unsigned local)
{
    bank.active=(uint8_t)local;bank.epoch=project_epoch+1u;
    uint32_t fingerprint=project_fingerprint();
    if(fw_store_save(n,&bank,sizeof bank))return 0;
    if(fw_store_load(n,&bank,sizeof bank)!=(int)sizeof bank||project_fingerprint()!=fingerprint)return 0;
    project_epoch=bank.epoch;return 1;
}
'''+app[b:]
    app=rep(app,"    return write_bank(n,local);\n}","    if(!write_bank(n,local))return 0;\n    project_active=project_slot;return 1;\n}")
    app=rep(app,"    if(!write_bank(n,local))return 0;\n    restore_project(&bank.p[local]);","    if((project_active!=project_slot||bank.epoch!=project_epoch||bank.active!=local)&&!write_bank(n,local))return 0;\n    restore_project(&bank.p[local]);project_active=project_slot;")
    app=rep(app,"project_slot=(int)(chosen*2u+bank.active);restore_project","project_slot=project_active=(int)(chosen*2u+bank.active);restore_project")
    # Clock is a global setting, not a slot selector. K3 previously mirrored OCT +/-.
    app=rep(app,"[P_GLOBAL] = { G_MASTER_ENABLE, G_MASTER_AMOUNT, G_MASTER_DECAY, G_MIDI, G_KEYS_GRAIN, G_OCT, G_REV_MON }","[P_GLOBAL] = { G_MASTER_ENABLE, G_MASTER_AMOUNT, G_MASTER_DECAY, G_MIDI, G_KEYS_GRAIN, G_CLOCK, G_REV_MON }")
    app=rep(app,"G_MASTER_DECAY, G_MASTER_ENABLE, G_REV_MON,","G_MASTER_DECAY, G_MASTER_ENABLE, G_REV_MON, G_CLOCK,")
    app=rep(app,"A_DSEQ_LANE };","A_DSEQ_LANE, A_CLOCK };")
    app=rep(app,'    [G_REV_MON] =','    [G_CLOCK] = { "CLOCK", B_APP, A_CLOCK, F_ENUM, 0, 2, 1, (const char* const[]){"INT","USB","TRS"} },\n    [G_REV_MON] =')
    app=rep(app,"    case A_OCT: return key_oct;","    case A_CLOCK: return ls_clock_mode;\n    case A_OCT: return key_oct;")
    app=rep(app,"    case A_OCT: key_oct = (int)v; break;","    case A_CLOCK: if(ls_clock_mode!=v){ls_clock_mode=(int16_t)v;ls_transport_reset++;} break;\n    case A_OCT: key_oct = (int)v; break;")
    app=rep(app,'if(page==P_PROJECT) str_cpy(s,"SLOTS",sizeof s);','if(page==P_PROJECT) str_cpy(s,"PRESETS",sizeof s);')
    app=rep(app,'"ORB CONTROL", "DRUM SEQ", "PROJECT"','"ORB CONTROL", "DRUM SEQ", "PROJECT"')
    a=app.index(b"static void draw_project(void)");b=app.index(b"static void draw_page(void)",a)
    app=app[:a]+b'''static void draw_project(void)
{
    static int last=-1;
    int sig=project_slot+4*(int)project_occupied+64*(project_active+1)+512*project_action+1024*(project_result+3);
    if(shown_page==page&&last==sig)return;
    last=sig;
    char v[12];
    cv_begin(240,VIS_H,C_BG);
    for(int i=0;i<4;i++){
        int y=i*24;
        if(project_slot==i)cv_rect(0,y,3,23,C_WARM);
        fmt_int(v,i+1);cv_text(10,y+4,&FONT_S,v,project_slot==i?C_WARM:C_WHITE);
        cv_text(40,y+4,&FONT_S,(project_occupied&(1u<<i))?"SAVED":"EMPTY",(project_occupied&(1u<<i))?C_WHITE:C_GRAY);
        if(project_active==i)cv_text(168,y+4,&FONT_S,"ACTIVE",C_COOL);
        cv_rect(0,y+23,240,1,C_LINE);
    }
    cv_blit(0,26);le_prepare();
    cv_begin(240,VIS_H,C_BG);
    cv_text(8,1,&FONT_S,"SELECT: SLOT",C_GRAY);
    cv_text(8,22,&FONT_S,"SAVE: STORE",C_WHITE);
    cv_text(125,22,&FONT_S,"EDIT: LOAD",C_WHITE);
    cv_text(8,43,&FONT_S,project_action?"SAVE AGAIN TO REPLACE":project_result==1?"PRESET SAVED":project_result==2?"PRESET LOADED":project_result==-3?"EMPTY SLOT":project_result<0?"STORAGE ERROR":"HOME: EXIT",C_WARM);
    cv_text(8,65,&FONT_S,"CLOCK SET IN GLOBAL",C_GRAY);
    cv_blit(0,144);le_prepare();
}
'''+app[b:]
    app=rep(app,"    draw_slots();\n    if (shown_page != page","    if(page==P_PROJECT){draw_project();shown_page=page;return;}\n    draw_slots();\n    if (shown_page != page")
    # project view returns early, so explicitly keep the button/keyboard LEDs accurate.
    a=app.index(b"    if(page==P_PROJECT){\n        if(in->knob")
    b=app.index(b"    if (in->pressed & FW_BIT(FW_BTN_PLAY))",a)
    app=app[:a]+b'''    if(page==P_PROJECT){
        if(in->knob[FW_KNOB_SELECT]){
            project_slot=project_clamp(project_slot+in->knob[FW_KNOB_SELECT],0,3);
            project_action=project_result=0;
        }
        if(in->pressed&FW_BIT(FW_BTN_SAVE)){
            if(project_action||!(project_occupied&(1u<<project_slot))){
                project_result=project_save()?1:-1;project_action=0;project_scan();
            }else{project_action=1;project_result=0;}
        }else if(in->pressed&FW_BIT(FW_BTN_EDIT)){
            project_action=0;
            project_result=!(project_occupied&(1u<<project_slot))?-3:project_load_slot()?2:-2;
            project_scan();
        }
        for(unsigned j=0;j<FW_BTN_COUNT;j++)
            fw_led_button(j,j==FW_BTN_SAVE||(j==FW_BTN_EDIT&&(project_occupied&(1u<<project_slot))));
        fw_leds_keys(0);
        draw_page();return;
    }
    if(in->pressed&FW_BIT(FW_BTN_SAVE)){
        page=P_PROJECT;project_action=project_result=0;project_scan();draw_page();return;
    }
'''+app[b:]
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
