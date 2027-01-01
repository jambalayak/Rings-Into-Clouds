#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13N: stop on successful recall; genre-filtered preset browser.

Keep sixty-two factory records exact, replace two redundant Synth sounds, preserve sixteen writable user slots, prior DSP
buffers and storage ABI. Only app UI/transport changes are linked natively.
"""
import argparse,array,hashlib,json,math,re,subprocess,sys,wave
from pathlib import Path
from stage13a_presets import build_host,run
from stage13m2_followup import native,render
from stage13i_collections import author_source,records
from stage13c_factory_qa import stats

BASE_NAMES=["Glass Orbits","Frozen Cathedral","Velvet Machine","Broken Satellites","Rust Engine","Silver Rain","Feedback Alley","Clockwork Garden","Binary Stars","Ghost Choir","Lunar Machinery","Pelog Moon","Fractured Memory","Submerged Piano","Living Sky","Deep Space","Copper Chimes","Tape Ruins","Ice Mallets","Bhairav Bells","Shree Gongs","Iron Teeth","Wooden Organ","Static Bloom","Furnace Dub","Broken Circuit","Midnight Glass","Black Coil","Dust Bloom","Grain Fossil","Loop of Light","Shimmer Tapes","Shattered Glass","Micro Mosaic","Corroded Pulse","Pocket Wire","Velvet Pocket","Rubber City","Disco Relay","Locked Garden","Backbeat Bloom","Prism Keys","Sidewalk Skip","Violet Harp","Syncopated Sun","Neon FM","Snowfall","Midnight Shuffle","Clap Theory","Golden Meter","Neon Highway","Bronze Ritual","Eight Bit Dust","Chrome Sunset","Night Drive","Laser Arcade","VHS Memory","Purple Horizon","Magnetic Dust","Digital Romance","Turbo Palace","Afterglow City","Electric Dawn","Night Organ"]
GROUPS={"Ambient":[2,3,10,14,15,16,23,27,32,47,55,64],"Cinematic":[1,6,8,9,12,17,19,20,21,40,42,44,52,61],"Gritty":[4,5,7,13,18,22,24,25,26,28,29,30,33,34,35,53,59],"Groove":[11,31,36,37,38,39,41,43,45,48,49,50],"Synth":[46,51,54,56,57,58,60,62,63]}
MAP=[next(i for i,slots in enumerate(GROUPS.values(),1) if slot in slots) for slot in range(1,65)]

def replace(s,old,new):
    assert s.count(old)==1,(old,s.count(old))
    return s.replace(old,new)

CATEGORY=r'''
/* Stable slot IDs; category navigation never loads or rewrites a record. */
static uint8_t project_category;
static const uint8_t rs_factory_category[64]={MAP};
static const char* const rs_category_names[]={"All presets","Ambient","Cinematic","Gritty","Groove","Synth","User presets","Preset controls"};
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


# Keep the old recipe generator's internal group ID for its chorus and patch
# defaults; the actual browser assigns these slots to Ambient and Cinematic.
# Two complementary drone textures, no drum accents or automatic freeze.
DRONES=[
    dict(slot=55,old="Night Drive",name="Ocean of Echoes",group="Synthwave",
         settings=[[48,0],[1,1,44,38,96,53,43],[32,-12,40,32,97,1],
                   [0,58,58,76,62,48,54,100,12],[2,42,48],[45,92,67],[0,0],
                   [43,1,0,0,16,20,47,50,0,0]],
         notes=[43,43,43,43,50,50,50,50,43,43,43,43,55,55,55,55],
         flags=[1,0,0,0]*4,drums=[0]*16),
    dict(slot=61,old="Turbo Palace",name="Gravity Well",group="Synthwave",
         settings=[[52,0],[2,1,72,46,95,60,41],[30,7,62,28,96,1],
                   [2,56,64,82,47,64,65,100,0],[2,40,57],[48,94,68],[0,0],
                   [38,1,0,0,16,20,45,50,0,0]],
         notes=[38,38,38,38,45,45,45,45,38,38,38,38,50,50,50,50],
         flags=[1,0,0,0]*4,drums=[0]*16),
]
NAMES=BASE_NAMES[:]
for d in DRONES:
    assert NAMES[d['slot']-1]==d['old']
    NAMES[d['slot']-1]=d['name']

def install_drones(root,work):
    app=root/'firmware/apps/locus/app.c';host=root/'host/sim.c'
    s=app.read_text();original=host.read_text()
    matches,old=records(s)
    gen=author_source(DRONES)
    # Independent slow movement, bounded feedback (never modulate gain).
    extra=r'''
    le_param[LP_RES_LOC]=720;le_param[LP_LOC_OUT]=610;
    le_drum_send=0;
    for(unsigned p=0;p<LS_PATTERNS;p++)for(unsigned j=0;j<LS_STEPS;j++){
        ls_drums[p][j]=0;
        ls_pat[p].step[j].flags &= ~LS_DRUM_ACCENT;
    }
    for(unsigned i=0;i<7;i++)for(unsigned j=0;j<4;j++)rs_orb_set_route(i,j,ORB_OFF);
    const uint16_t slow[2][4]={{4,7,11,17},{3,8,13,19}};
    const int8_t amounts[2][4]={{12,9,13,8},{10,13,11,9}};
    const unsigned kset=r->slot==54?0:1;
    for(unsigned k=0;k<4;k++){
        mod_ui.lfo[k].increment=slow[kset][k]*42950u;
        const uint8_t dest[4]={4,2,5,11};
        mod_ui.route[k]=(le_mod_route_t){(uint8_t)(4+k),dest[k],amounts[kset][k]};
    }
'''
    # Reuse the production recipe generator, preserving record ABI.
    gen=replace(gen,'    if(!le_mod_valid(&mod_ui))abort();',extra+'    if(!le_mod_valid(&mod_ui))abort();')
    anchor='    if (str_eq(cmd, "rdeja"))'
    host.write_text(replace(replace(original,'#include "app.c"','#include "app.c"\n'+gen),anchor,'    if(str_eq(cmd,"stage13ndump"))rs13i_dump();\n'+anchor))
    try:
        build_host(root,work)
        out=run(root,['stage13ndump']).stdout
    finally:
        host.write_text(original)
    data={int(i):bytes.fromhex(v) for i,v in re.findall(r'^RS13I (\d+) ([0-9a-f]+)$',out,re.M)}
    assert set(data)=={55,61} and all(len(v)==len(old[0]) for v in data.values())
    for i,m in reversed(list(enumerate(matches))):
        if i+1 in data:s=s[:m.start(1)]+','.join(map(str,data[i+1]))+s[m.end(1):]
    s,n=re.subn(r'static const char\* const rs_factory_names\[64\]=\{[^\n]+\};',
              'static const char* const rs_factory_names[64]={'+','.join(json.dumps(n) for n in NAMES)+'};',s)
    assert n==1
    _,new=records(s)
    assert [i+1 for i,(a,b) in enumerate(zip(old,new)) if a!=b]==[55,61]
    assert len(set(new))==64
    app.write_text(s)

def drone_audio(root,work):
    report={}
    for d in DRONES:
        slot=d['slot'];path=work/f'drone-{slot}.wav'
        run(root,['master 800','frames 10',f'knob PRESET {slot}','frames 3',
                  'btn PLAY','frames 1','btn PLAY up','frames 7200',f'wav {path}'])
        v=stats(path)
        with wave.open(str(path),'rb') as w:
            assert w.getnchannels()==2 and w.getnframes()>=w.getframerate()*108
            x=array.array('h',w.readframes(w.getnframes()))
        if sys.byteorder!='little':x.byteswap()
        diff=math.sqrt(sum((a-b)**2 for a,b in zip(x[::2],x[1::2]))/(len(x)//2))
        assert v['peak']>=40 and v['rms']>=3 and not v['clip_samples'] and diff>=3,(slot,v,diff)
        assert max(v['window_rms'][-20:])>=3,(slot,'sustained tail silent')
        report[str(slot)]=dict(name=d['name'],peak=v['peak'],rms=v['rms'],
            stereo_difference_rms=round(diff,2),clip_samples=v['clip_samples'],seconds=108,
            last_10s_peak_window_rms=max(v['window_rms'][-20:]))
        path.unlink()
    return report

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
        for(int j=0;j<2;j++){
            project_slot=j?60:54;if(!project_load_slot())abort();
            if(rs_factory_category[project_slot]!=(j?2:1)||!le_sky_enabled||
               le_param[LP_LOC_MODE]!=(j?2:0)||le_param[LP_LOC_FB]!=(j?640:580)||
               le_param[LP_LOC_SPREAD]!=1000||le_mfx_get(0)!=2||le_drum_volume||
               !le_mod_valid(&mod_ui)||35+text_w(&FONT_S,rs_factory_names[project_slot])>190)abort();
            for(unsigned p=0;p<LS_PATTERNS;p++)for(unsigned k=0;k<LS_STEPS;k++)
                if(ls_drums[p][k])abort();
        }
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
    assert names and json.loads('['+names[1]+']')==BASE_NAMES
    records=re.findall(r'\{\.raw=\{([0-9,]+)\}\}',s)
    assert len(records)==64
    changed=patch(s)
    assert re.findall(r'\{\.raw=\{([0-9,]+)\}\}',changed)==records
    app.write_text(changed)
    install_drones(root,work)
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
    changed_slots=[i+1 for i,(a,b) in enumerate(zip(pcm,base['pcm_sha256'])) if a!=b]
    assert changed_slots==[55,61],changed_slots
    drones=drone_audio(root,work)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=base['final']['ram_free']-64 and final['pool_free']>=base['final']['pool_free'],final
    report=dict(final=final,recalls=192,stops_on_recall=True,category_counts={k:len(v) for k,v in GROUPS.items()},
                factory_records_preserved=62,user_slots=16,exact_pcm_presets=62,groups=GROUPS,
                replaced_slots=[55,61],drone_audio=drones,
                same_frame_recall_wins=True,empty_slot_preserves_play=True)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
    print('STAGE13N VERIFIED',json.dumps(report),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
