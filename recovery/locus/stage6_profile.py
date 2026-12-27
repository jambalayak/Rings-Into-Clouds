#!/usr/bin/env python3
"""Stage 6 only overlays project storage, panel and control-rate transport."""
import argparse
from pathlib import Path
import orbiter_profile as prev
sky=prev.sky
rep=sky.replace
HOST="host/sim.c"
def expected(root):
    files=prev.expected(root)
    app,header,seq=(files[p] for p in (sky.APP,sky.HEADER,prev.SEQ))
    here=Path(__file__).parent/"stage6"
    header=rep(header,"extern volatile orb_view_t orb_view;","extern volatile orb_view_t orb_view;\nextern volatile int16_t ls_clock_mode;\nextern volatile uint32_t ls_transport_reset,ls_clock_dropped;\nvoid ls_midi_realtime(uint8_t status);")
    # Preserve exactly the Stage 5 internal tick; external clock advances a
    # virtual 1000-sample quantum per MIDI pulse (6000 per sixteenth).
    seq=rep(seq,"uint32_t base_samples, unsigned play) {","uint32_t base_samples, unsigned play, uint32_t quantum) {")
    seq=rep(seq,"if(s->remaining>=48){s->remaining-=48;return o;}","if(s->remaining>=quantum){s->remaining-=quantum;return o;}")
    seq=rep(seq,"const uint32_t late=48u-s->remaining;","const uint32_t late=quantum-s->remaining;")
    seq=rep(seq,"static uint8_t pitch_standard=60,pitch_orbiter=60,pending_t3;","static uint8_t pitch_standard=60,pitch_orbiter=60,pending_t3;\n"+(here/"clock.inc").read_text())
    seq=rep(seq,"    const int play=ls_param[LS_PLAY]!=0;","    const unsigned pulse=clock_event();\n    const int play=ls_param[LS_PLAY]!=0;\n    unsigned ext_step=0;\n    if(ext_mode&&pulse){ext_step=ext_sub==0;ext_sub=(ext_sub+1u)%6u;}")
    seq=rep(seq,"if(play && !was_playing){","if(play && !was_playing && (!ext_mode || step_i<0)){")
    seq=rep(seq,"        step_phase+=steps_per_s*TICK_S/dur;\n        if(step_phase>=1.f){","        if(!ext_mode)step_phase+=steps_per_s*TICK_S/dur;\n        if(ext_mode?ext_step:step_phase>=1.f){")
    seq=rep(seq,"o=rs_orbiter_tick(&orb,&c,720000u/(unsigned)bpm,1);","if(!ext_mode||pulse)o=rs_orbiter_tick(&orb,&c,ext_mode?6000u:720000u/(unsigned)bpm,1,ext_mode?1000u:48u);")
    seq=rep(seq,"}else {orb.running=0;orb.remaining=0;pending_t3=0;}","}else {if(!ext_mode){orb.running=0;orb.remaining=0;}pending_t3=0;}")
    app=rep(app,"P_DRUM_SEQ, P_COUNT","P_DRUM_SEQ, P_PROJECT, P_COUNT")
    app=rep(app,'"ORB CONTROL", "DRUM SEQ" };','"ORB CONTROL", "DRUM SEQ", "PROJECT" };')
    app=rep(app,"    [P_DRUM_SEQ] = { S_PATTERN, S_LENGTH, S_BPM, DSEQ_LANE, S_SWING, -1, -1 },","    [P_DRUM_SEQ] = { S_PATTERN, S_LENGTH, S_BPM, DSEQ_LANE, S_SWING, -1, -1 },\n    [P_PROJECT] = { -1,-1,-1,-1,-1,-1,-1 },")
    a=app.index(b"static store_t st FW_POOL;");b=app.index(b"/* ---- drawing",a)
    app=app[:a]+(here/"project.inc").read_bytes()+b"\n"+app[b:]
    app=rep(app,"        if (m.status == 0xFAu || m.status == 0xFBu)\n            ls_param[LS_PLAY] = 1;\n        else if (m.status == 0xFCu)\n            ls_param[LS_PLAY] = 0;","        if(!ls_clock_mode || m.cable==(uint8_t)(ls_clock_mode-1)) ls_midi_realtime(m.status);")
    a=app.index(b"    /* the transport, freeze, save */");b=app.index(b"    if (in->pressed & FW_BIT(FW_BTN_OCT_DOWN))",a)
    app=app[:a]+b'''    if(page==P_PROJECT){
        if(in->knob[FW_KNOB_SELECT]){project_slot=project_clamp(project_slot+in->knob[FW_KNOB_SELECT],0,3);project_action=project_result=0;}
        if(in->knob[FW_KNOB_ALGO]){ls_clock_mode=project_clamp(ls_clock_mode+in->knob[FW_KNOB_ALGO],0,2);ls_transport_reset++;project_action=0;}
        if(fm1_ms-save_ask_ms>=2500u)project_action=0;
        if(in->pressed&FW_BIT(FW_BTN_SAVE)){
            if(project_action==1){project_result=project_save()?1:-1;project_action=0;}
            else{project_action=1;project_result=0;save_ask_ms=in->ms;}
        }else if(in->pressed&FW_BIT(FW_BTN_PLAY)){
            if(project_action==2){project_result=project_load_slot()?2:-2;project_action=0;}
            else{project_action=2;project_result=0;save_ask_ms=in->ms;}
        }
        draw_page();return;
    }
    if(in->pressed&FW_BIT(FW_BTN_SAVE)){page=P_PROJECT;project_action=project_result=0;draw_page();return;}
    if (in->pressed & FW_BIT(FW_BTN_PLAY))
        ls_param[LS_PLAY] = (int16_t)!ls_param[LS_PLAY];
    if (in->pressed & FW_BIT(FW_BTN_REC))
        le_param[LP_LOC_FREEZE] = (int16_t)!le_param[LP_LOC_FREEZE];
'''+app[b:]
    app=rep(app,"    if (fm1_ms - save_ask_ms < 2500u)","    if(page==P_PROJECT) str_cpy(s,\"SLOTS\",sizeof s);\n    else if (fm1_ms - save_ask_ms < 2500u)")
    a=app.index(b"static void draw_page(void)")
    app=app[:a]+b'''static void draw_project(void)
{
    char v[12];
    cv_begin(240,VIS_H,C_BG);
    fmt_int(v,project_slot+1);cv_text(8,1,&FONT_S,"SLOT",C_GRAY);cv_text(65,1,&FONT_S,v,C_WHITE);
    cv_text(8,22,&FONT_S,"CLOCK",C_GRAY);cv_text(65,22,&FONT_S,ls_clock_mode==2?"TRS":ls_clock_mode==1?"USB":"INT",C_WHITE);
    cv_text(8,43,&FONT_S,project_action==1?"SAVE AGAIN":project_action==2?"PLAY AGAIN":project_result==1?"SAVED":project_result==2?"LOADED":project_result<0?"FAILED / EMPTY":"SAVE / PLAY LOAD",C_WARM);
    cv_text(8,65,&FONT_S,"SELECT SLOT / ALGO CLK",C_GRAY);
    cv_blit(0,VIS_Y);
}
'''+app[a:]
    app=rep(app,"        case P_DRUM_SEQ: draw_drum_steps(); break;","        case P_DRUM_SEQ: draw_drum_steps(); break;\n        case P_PROJECT: draw_project(); break;")
    files[sky.APP],files[sky.HEADER],files[prev.SEQ]=app,header,seq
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
