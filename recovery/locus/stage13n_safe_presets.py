#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13N: stop on successful recall; genre-filtered preset browser.

Keep factory identities and records, sixteen writable user slots, prior DSP
buffers and storage ABI. Only app UI/transport changes are linked natively.
"""
import argparse,hashlib,json,re,subprocess,sys
from pathlib import Path
from stage13a_presets import build_host,run
from stage13m2_followup import native,render

NAMES=["Glass Orbits","Frozen Cathedral","Velvet Machine","Broken Satellites","Rust Engine","Silver Rain","Feedback Alley","Clockwork Garden","Binary Stars","Ghost Choir","Lunar Machinery","Pelog Moon","Fractured Memory","Submerged Piano","Living Sky","Deep Space","Copper Chimes","Tape Ruins","Ice Mallets","Bhairav Bells","Shree Gongs","Iron Teeth","Wooden Organ","Static Bloom","Furnace Dub","Broken Circuit","Midnight Glass","Black Coil","Dust Bloom","Grain Fossil","Loop of Light","Shimmer Tapes","Shattered Glass","Micro Mosaic","Corroded Pulse","Pocket Wire","Velvet Pocket","Rubber City","Disco Relay","Locked Garden","Backbeat Bloom","Prism Keys","Sidewalk Skip","Violet Harp","Syncopated Sun","Neon FM","Snowfall","Midnight Shuffle","Clap Theory","Golden Meter","Neon Highway","Bronze Ritual","Eight Bit Dust","Chrome Sunset","Night Drive","Laser Arcade","VHS Memory","Purple Horizon","Magnetic Dust","Digital Romance","Turbo Palace","Afterglow City","Electric Dawn","Night Organ"]
GROUPS={"Ambient":[2,3,10,14,15,16,23,27,32,47,64],"Cinematic":[1,6,8,9,12,17,19,20,21,40,42,44,52],"Gritty":[4,5,7,13,18,22,24,25,26,28,29,30,33,34,35,53,59],"Groove":[11,31,36,37,38,39,41,43,45,48,49,50],"Synthwave":[46,51,54,55,56,57,58,60,61,62,63]}
MAP=[2,1,1,3,3,2,3,2,2,1,4,2,3,1,1,1,2,3,2,2,2,3,1,3,3,3,1,3,3,3,4,1,3,3,3,4,4,4,4,2,4,2,4,2,4,5,1,4,4,4,5,2,3,5,5,5,5,5,3,5,5,5,5,1]

def replace(s,old,new):
    assert s.count(old)==1,(old,s.count(old))
    return s.replace(old,new)

CATEGORY=r'''
/* Stable slot IDs; category navigation never loads or rewrites a record. */
static uint8_t project_category;
static const uint8_t rs_factory_category[64]={MAP};
static const char* const rs_category_names[]={"All presets","Ambient","Cinematic","Gritty","Groove","Synthwave","User presets","Preset controls"};
static int rs_category_contains(int slot){
    return slot>=0&&slot<RS_PRESET_COUNT&&
        (project_category==0||
         (project_category==6&&slot>=RS_FACTORY_COUNT)||
         (project_category>=1&&project_category<=5&&slot<RS_FACTORY_COUNT&&rs_factory_category[slot]==project_category));
}
static int rs_category_count(void){
    int n=0;for(int i=0;i<RS_PRESET_COUNT;i++)n+=rs_category_contains(i);return n;
}
static int rs_category_slot(int index){
    for(int i=0;i<RS_PRESET_COUNT;i++)if(rs_category_contains(i)&&index--==0)return i;
    return -1;
}
static int rs_category_index(int slot){
    int n=0;for(int i=0;i<RS_PRESET_COUNT;i++)if(rs_category_contains(i)){
        if(i==slot)return n;n++;
    }return -1;
}
static void rs_category_sync(void){
    if(project_controls)return;
    if(!rs_category_contains(project_slot))project_category=0;
}
static void rs_category_move(int delta){
    int c=((int)project_category+delta%8+8)%8;
    project_category=(uint8_t)c;project_controls=c==7;
    if(!project_controls&&!rs_category_contains(project_slot))project_slot=rs_category_slot(0);
}
static void rs_category_select(int delta){
    int n=rs_category_count(),i=rs_category_index(project_slot);
    if(n>0){if(i<0)i=0;project_slot=rs_category_slot(project_clamp(i+delta,0,n-1));}
}
'''.replace("MAP",",".join(map(str,MAP)))

def patch(s):
    # Stage 13J already serializes the entire restore and restore_project
    # increments ls_transport_reset: the consumer clears queued clock bytes,
    # pending T3, resets the Standard position and Orbiter before next tick.
    s=replace(s,'    const int16_t prior_play=ls_param[LS_PLAY];\n','')
    s=replace(s,'    ls_param[LS_PLAY]=prior_play;','    ls_param[LS_PLAY]=0;')
    # Recall wins over a simultaneous PLAY press. An invalid recall must not
    # alter existing transport or discard an explicit PLAY press.
    s=replace(s,'static void rs_preset_recall_delta(int32_t delta){\n    if(!delta)return;',
                'static int rs_preset_recall_delta(int32_t delta){\n    if(!delta)return 0;')
    s=replace(s,'static int rs_preset_recall_delta(int32_t delta){',CATEGORY+'\nstatic int rs_preset_recall_delta(int32_t delta){')
    s=replace(s,'if(project_load_slot()){project_result=2;shown_page=-1;touched=-1;}\n    else{project_slot=old;project_result=-2;project_scan();shown_page=-1;}',
                'if(project_load_slot()){rs_category_sync();project_result=2;shown_page=-1;touched=-1;return 1;}\n    else{project_slot=old;project_result=-2;project_scan();shown_page=-1;return 0;}')
    s=replace(s,'        rs_preset_recall_delta(in->knob[FW_KNOB_PRESET]);\n        recall_input=*in;recall_input.knob[FW_KNOB_PRESET]=0;in=&recall_input;',
                '        int recalled=rs_preset_recall_delta(in->knob[FW_KNOB_PRESET]);\n        recall_input=*in;recall_input.knob[FW_KNOB_PRESET]=0;\n        if(recalled)recall_input.pressed&=~FW_BIT(FW_BTN_PLAY);\n        in=&recall_input;')
    s=replace(s,'if(in->knob[FW_KNOB_ALGO]){project_controls=!project_controls;project_action=project_result=0;shown_page=-1;}',
                'if(in->knob[FW_KNOB_ALGO]){rs_category_move(in->knob[FW_KNOB_ALGO]);project_action=project_result=0;shown_page=-1;}')
    s=replace(s,'project_slot=project_clamp(project_slot+in->knob[FW_KNOB_SELECT],0,RS_PRESET_COUNT-1);','rs_category_select(in->knob[FW_KNOB_SELECT]);')
    s=replace(s,'                    project_slot=RS_FACTORY_COUNT;','                    project_category=6;project_slot=RS_FACTORY_COUNT;')
    s=replace(s,'if(in->pressed&FW_BIT(FW_BTN_SAVE)){project_controls=0;project_action=project_result=0;shown_page=-1;}',
                'if(in->pressed&FW_BIT(FW_BTN_SAVE)){project_controls=0;project_category=0;project_action=project_result=0;shown_page=-1;}')
    s=replace(s,'page=P_PROJECT;project_controls=0;project_action=project_result=0;',
                'page=P_PROJECT;project_controls=0;project_category=0;project_action=project_result=0;')
    s=replace(s,'    char num[16];fmt_int(num,project_slot+1);\n    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Presets",C_WHITE);\n    cv_text(167,4,&FONT_S,num,C_WARM);cv_text(201,4,&FONT_S,"/80",C_GRAY);',
                '''    rs_category_sync();
    int count=rs_category_count(),index=rs_category_index(project_slot);
    char num[16];fmt_int(num,index+1);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,rs_category_names[project_category],C_WHITE);
    cv_text(167,4,&FONT_S,num,C_WARM);fmt_int(num,count);cv_text(198,4,&FONT_S,"/",C_GRAY);cv_text(209,4,&FONT_S,num,C_GRAY);''')
    s=replace(s,'    int top=project_slot-3;if(top<0)top=0;if(top>RS_PRESET_COUNT-7)top=RS_PRESET_COUNT-7;\n    for(int k=0;k<7;k++){\n        int i=top+k,selected=i==project_slot;',
                '''    int top=project_clamp(index-3,0,count>7?count-7:0);
    for(int k=0;k<7;k++){
        int i=rs_category_slot(top+k),selected=i==project_slot;
        if(i<0){cv_begin(240,24,C_BG);cv_blit(0,24+k*24);le_prepare();continue;}''')
    s=replace(s,'if(!rs_banner_active||project_active<0)return;','if(page==P_PROJECT||!rs_banner_active||project_active<0)return;')
    s=replace(s,'"ALGO: CTRL"','"ALGO: GROUP"')
    s=replace(s,'"ALGO: PRESET LIST"','"ALGO: GROUP"')
    return s

HOST=r'''
    if(str_eq(cmd,"stage13n")){
        uint32_t epoch=project_epoch;
        unsigned seen[64]={0};
        fw_input_t in={0};in.master=800;
        for(int pass=0;pass<3;pass++)for(int n=0;n<64;n++){
            int slot=pass==0?n:pass==1?63-n:(n*23)%64;
            ls_param[LS_PLAY]=1;host_frames(10);
            project_slot=slot;unsigned reset=ls_transport_reset;
            if(!project_load_slot()||project_active!=slot||ls_param[LS_PLAY]||
               ls_transport_reset==reset||project_epoch!=epoch)abort();
            host_frames(3);if(ls_param[LS_PLAY])abort();
        }
        for(int i=1;i<=5;i++){
            project_category=i;project_controls=0;
            int count=rs_category_count();if(count<7)abort();
            for(int n=0;n<count;n++){
                int slot=rs_category_slot(n);
                if(slot<0||slot>=64||rs_category_index(slot)!=n)abort();
                seen[slot]++;
            }
        }
        for(int i=0;i<64;i++)if(seen[i]!=1)abort();
        project_category=0;project_controls=0;project_slot=0;
        if(!project_load_slot())abort();
        page=P_PROJECT;shown_page=-1;
        for(int c=1;c<=7;c++){
            unsigned old=project_active;
            in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
            if(project_category!=c||project_active!=old)abort();
            if(c<7&&!rs_category_contains(project_slot))abort();
        }
        in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        if(project_category||project_controls)abort();
        in.knob[FW_KNOB_PRESET]=1;in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
        if(ls_param[LS_PLAY])abort();
        in.knob[FW_KNOB_PRESET]=0;app_frame(&in);
        if(!ls_param[LS_PLAY])abort();
        project_slot=64;project_category=6;project_controls=0;
        if(project_load_slot()||!ls_param[LS_PLAY])abort();
        if(project_epoch!=epoch)abort();
        puts("STAGE13N PASS 192 recalls, category coverage, ALGO browse, same-frame recall wins, empty slot preserves PLAY");
    }
'''

def main(root):
    work=root/'build/stage13n';work.mkdir(parents=True,exist_ok=True)
    base=json.loads((root/'build/stage13m2-followup/verification.json').read_text())
    app=root/'firmware/apps/locus/app.c';s=app.read_text()
    names=re.search(r'rs_factory_names\[64\]=\{([^\n]+)\};',s)
    assert names and json.loads('['+names[1]+']')==NAMES
    records=re.findall(r'\{\.raw=\{([0-9,]+)\}\}',s)
    assert len(records)==64
    changed=patch(s)
    assert re.findall(r'\{\.raw=\{([0-9,]+)\}\}',changed)==records
    app.write_text(changed)
    host=root/'host/sim.c';original=host.read_text()
    anchor='    if (str_eq(cmd, "rdeja"))'
    host.write_text(replace(original,anchor,HOST+anchor))
    try:
        build_host(root,work)
        out=run(root,['stage13n']).stdout
        assert 'STAGE13N PASS' in out,out
        print(out)
        for i in range(8):
            path=work/f'category-{i}.ppm'
            run(root,['btn SAVE','frames 1','btn SAVE up','frames 2',f'knob ALGO {i}','frames 2',f'screen {path}'])
            assert path.stat().st_size>240*240*3
    finally:
        host.write_text(original)
    pcm,_=render(root,work)
    assert pcm==base['pcm_sha256'],[i+1 for i,(a,b) in enumerate(zip(pcm,base['pcm_sha256'])) if a!=b]
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=base['final']['ram_free']-64 and final['pool_free']>=base['final']['pool_free'],final
    report=dict(final=final,recalls=192,stops_on_recall=True,category_counts={k:len(v) for k,v in GROUPS.items()},
                factory_records_unchanged=True,user_slots=16,exact_pcm_presets=64,groups=GROUPS,
                same_frame_recall_wins=True,empty_slot_preserves_play=True)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
    print('STAGE13N VERIFIED',json.dumps(report),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
