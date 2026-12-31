#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13A: immutable 64-sound bank, sixteen persistent user slots.
The host generates project records with the actual Stage 12S ABI.  Native
recall uses the same verified restore_project path as user presets, with no
new DSP or heap allocations and no flash writes on recall.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys

from stage13a_storage import replace

HERE=Path(__file__).parent

PERSIST=r'''
#define RS_FACTORY_COUNT 64
#define RS_USER_COUNT (2*(int)FW_STORE_SLOTS)
#define RS_PRESET_COUNT (RS_FACTORY_COUNT+RS_USER_COUNT)
static int project_controls;
static int rs_user_occupied(int slot){
    return slot>=RS_FACTORY_COUNT && slot<RS_PRESET_COUNT &&
        (project_occupied & (1u<<(slot-RS_FACTORY_COUNT)));
}
static int rs_preset_available(int slot){
    return (slot>=0&&slot<RS_FACTORY_COUNT)||rs_user_occupied(slot);
}
static int project_save(void)
{
    if(project_slot<RS_FACTORY_COUNT||project_slot>=RS_PRESET_COUNT)return 0;
    unsigned u=(unsigned)(project_slot-RS_FACTORY_COUNT),n=u/2u,local=u&1u;
    ls_param[LS_PLAY]=0;ls_transport_reset++;
    read_bank(n);
    capture_core(&bank.p[local].core);capture_extra(&bank.p[local]);
    bank.valid|=(uint8_t)(1u<<local);
    if(!write_bank(n,local))return 0;
    project_active=project_slot;project_occupied|=1u<<u;return 1;
}
static int project_load_slot(void)
{
    if(project_slot<0||project_slot>=RS_PRESET_COUNT)return 0;
    if(project_slot<RS_FACTORY_COUNT){
        const project_t* p=&rs_factory_records[project_slot].p;
        if(!valid_core(&p->core)||!le_mod_valid(&p->mod))return 0;
        /* Retain the user's physical MIDI/clock settings for factory sounds. */
        int prior_clock=ls_clock_mode,prior_channel=midi_ch;
        restore_project(p);ls_clock_mode=prior_clock;midi_ch=prior_channel;
    }else{
        unsigned u=(unsigned)(project_slot-RS_FACTORY_COUNT),n=u/2u,local=u&1u;
        read_bank(n);
        if(!(bank.valid&(1u<<local)))return 0;
        restore_project(&bank.p[local]);
    }
    /* No write_bank here: preset browsing must not wear flash. */
    project_active=project_slot;
    return 1;
}
static void rs_preset_recall_delta(int32_t delta){
    if(!delta)return;
    int old=project_slot,dir=delta>0?1:-1;
    unsigned count=delta>RS_PRESET_COUNT||delta<-RS_PRESET_COUNT?RS_PRESET_COUNT:(unsigned)(delta>0?delta:-delta);
    int selection=project_active>=0?project_active:(dir>0?-1:RS_PRESET_COUNT);
    while(count--){
        do {selection+=dir;if(selection<0)selection=RS_PRESET_COUNT-1;if(selection>=RS_PRESET_COUNT)selection=0;}
        while(!rs_preset_available(selection));
    }
    project_slot=selection;project_action=0;
    if(project_load_slot()){project_result=2;shown_page=-1;touched=-1;}
    else{project_slot=old;project_result=-2;project_scan();shown_page=-1;}
}
'''

DRAW=r'''
static void draw_project(void){
    if(project_controls){
        if(shown_page==page)return;
        cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Preset controls",C_WHITE);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
        static const char* const labels[]={"R1 OUTPUT","R2 VOLUME","SKY","PATTERN"};
        int v[]={prm_get(O_RES_OUT)/10,le_r2_get(LE_R2_VOLUME)/10,le_sky_enabled,ls_param[LS_PATTERN]+1};
        for(unsigned i=0;i<4;i++){
            char b[16];fmt_int(b,v[i]);
            cv_begin(240,42,C_BG);rs_knob_number(6,8,i+1,C_WARM);
            cv_text(30,10,&FONT_S,labels[i],C_WHITE);
            cv_text(180,10,&FONT_S,i==2?(v[i]?"ON":"OFF"):b,C_WARM);
            cv_rect(0,41,240,1,C_LINE);cv_blit(0,24+42*i);le_prepare();
        }
        cv_begin(240,48,C_BG);cv_text(6,5,&FONT_O,"ALGO: PRESET LIST",C_GRAY);
        cv_text(6,24,&FONT_O,"PRST: RECALL",C_GRAY);cv_blit(0,192);le_prepare();return;
    }
    if(shown_page==page)return;
    char num[16];fmt_int(num,project_slot+1);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Presets",C_WHITE);
    cv_text(167,4,&FONT_S,num,C_WARM);cv_text(201,4,&FONT_S,"/80",C_GRAY);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    int top=project_slot-3;if(top<0)top=0;if(top>RS_PRESET_COUNT-7)top=RS_PRESET_COUNT-7;
    for(int k=0;k<7;k++){
        int i=top+k,selected=i==project_slot;
        char name[24];fmt_int(num,i+1);
        if(i<RS_FACTORY_COUNT)str_cpy(name,rs_factory_names[i],sizeof name);
        else{str_cpy(name,"User ",sizeof name);fmt_int(name+5,i-RS_FACTORY_COUNT+1);}
        cv_begin(240,24,selected?C_BAND:C_BG);
        if(selected)cv_rect(0,0,3,23,C_WARM);
        cv_text(7,4,&FONT_O,num,selected?C_WARM:C_GRAY);
        cv_text(35,4,&FONT_S,name,rs_preset_available(i)?C_WHITE:C_GRAY);
        const char* status=i==project_active?"ACTIVE":i<RS_FACTORY_COUNT?"FCT":rs_user_occupied(i)?"SAVED":"EMPTY";
        cv_text(236-text_w(&FONT_O,status),5,&FONT_O,status,i==project_active?C_WARM:C_GRAY);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,24+k*24);le_prepare();
    }
    cv_begin(240,48,C_BG);
    cv_text(5,3,&FONT_O,"SEL: BROWSE",C_GRAY);cv_text(151,3,&FONT_O,"EDIT: LOAD",C_WHITE);
    cv_text(5,18,&FONT_O,"SAVE: STORE",C_WHITE);cv_text(151,18,&FONT_O,"ALGO: CTRL",C_GRAY);
    const char* status=project_action?"SAVE AGAIN TO REPLACE":project_result==1?"PRESET SAVED":project_result==2?"PRESET LOADED":project_result==3?"SELECT USER SLOT":project_result==-3?"EMPTY SLOT":project_result<0?"STORAGE ERROR":"PRST: GLOBAL RECALL";
    cv_text(5,33,&FONT_O,status,C_WARM);cv_blit(0,192);le_prepare();
}
'''

INPUT=r'''
    if(page==P_PROJECT){
        if(in->knob[FW_KNOB_ALGO]){project_controls=!project_controls;project_action=project_result=0;shown_page=-1;}
        if(project_controls){
            int a=in->knob[FW_KNOB_1],b=in->knob[FW_KNOB_2],c=in->knob[FW_KNOB_3],d=in->knob[FW_KNOB_4];
            if(a)prm_set(O_RES_OUT,prm_get(O_RES_OUT)+a*10);
            if(b)le_r2_set(LE_R2_VOLUME,le_r2_get(LE_R2_VOLUME)+b*10);
            if(c)le_sky_enabled=c>0;
            if(d)prm_set(S_PATTERN,project_clamp(ls_param[LS_PATTERN]+d,0,LS_PATTERNS-1));
            if(a||b||c||d)shown_page=-1;
            if(in->pressed&FW_BIT(FW_BTN_SAVE)){project_controls=0;project_action=project_result=0;shown_page=-1;}
        }else{
            if(in->knob[FW_KNOB_SELECT]){
                project_slot=project_clamp(project_slot+in->knob[FW_KNOB_SELECT],0,RS_PRESET_COUNT-1);
                project_action=project_result=0;shown_page=-1;
            }
            if(in->pressed&FW_BIT(FW_BTN_SAVE)){
                if(project_slot<RS_FACTORY_COUNT){
                    project_slot=RS_FACTORY_COUNT;
                    while(project_slot<RS_PRESET_COUNT-1&&rs_user_occupied(project_slot))project_slot++;
                    project_action=0;project_result=3;
                }else if(project_action||!rs_user_occupied(project_slot)){
                    project_result=project_save()?1:-1;project_action=0;project_scan();
                }else{project_action=1;project_result=0;}
                shown_page=-1;
            }else if(in->pressed&FW_BIT(FW_BTN_EDIT)){
                project_action=0;
                project_result=!rs_preset_available(project_slot)?-3:project_load_slot()?2:-2;
                shown_page=-1;
            }
        }
        for(unsigned j=0;j<FW_BTN_COUNT;j++)fw_led_button(j,j==FW_BTN_SAVE||(j==FW_BTN_EDIT&&rs_preset_available(project_slot)));
        fw_leds_keys(0);draw_page();return;
    }
    if(in->pressed&FW_BIT(FW_BTN_SAVE)){
        page=P_PROJECT;project_controls=0;project_action=project_result=0;
        if(project_active>=0)project_slot=project_active;
        project_scan();shown_page=-1;draw_page();return;
    }
'''

HOSTTEST=r'''
    if (str_eq(cmd, "presetcheck")){
        /* Seed the existing exact two-object ABI, including saved routing.
           No migration writes are permitted during boot or recall. */
        for(unsigned n=0;n<2;n++){
            memset(&bank,0,sizeof bank);bank.magic=BANK_MAGIC;bank.size=sizeof bank;
            bank.epoch=7+n;bank.active=1;bank.valid=3;
            for(unsigned j=0;j<2;j++){
                bank.p[j]=rs_factory_records[2*n+j].p;
                bank.p[j].core.ls[LS_BPM]=(int16_t)(110+2*n+j);
            }
            if(fw_store_save(n,&bank,sizeof bank))abort();
        }
        project_load();project_scan();
        if(project_active!=67||project_occupied!=15u||ls_param[LS_BPM]!=113||rs_orb_route(0,0)!=ORB_STRUM||rs_orb_route(2,0)!=16||le_r2_get(LE_R2_VOLUME)!=240)abort();
        uint32_t initial_hash=2166136261u;
        for(unsigned i=0;i<sizeof host_store;i++)initial_hash=(initial_hash^((uint8_t*)host_store)[i])*16777619u;
        unsigned initial_lo=0;for(unsigned i=0;i<FW_STORE_SLOTS;i++)initial_lo+=host_store_len[i];
        for(int i=0;i<64;i++){
            project_slot=i;if(!project_load_slot()||project_active!=i||ls_param[LS_PLAY])abort();
            if(!valid_core(&rs_factory_records[i].p.core)||!le_mod_valid(&mod_ui))abort();
            if(35+text_w(&FONT_S,rs_factory_names[i])>190)abort();
        }
        unsigned after_lo=0;for(unsigned i=0;i<FW_STORE_SLOTS;i++)after_lo+=host_store_len[i];
        uint32_t after_hash=2166136261u;
        for(unsigned i=0;i<sizeof host_store;i++)after_hash=(after_hash^((uint8_t*)host_store)[i])*16777619u;
        if(initial_lo!=after_lo||initial_hash!=after_hash)abort();
        project_slot=0;if(!project_load_slot())abort();
        rs_preset_recall_delta(-1);if(project_active!=67)abort(); /* skip empty user slots */
        rs_preset_recall_delta(1);if(project_active!=0)abort();
        for(int i=64;i<80;i++){
            project_slot=i;ls_param[LS_BPM]=(int16_t)(80+i-64);
            if(!project_save())abort();
        }
        project_scan();if(project_occupied!=0xffffu)abort();
        for(int i=64;i<80;i++){
            project_slot=i;if(!project_load_slot()||ls_param[LS_BPM]!=80+i-64)abort();
        }
        uint32_t epoch=project_epoch;
        project_slot=0;if(!project_load_slot())abort();
        rs_preset_recall_delta(-1);if(project_active!=79)abort();
        rs_preset_recall_delta(1);if(project_active!=0)abort();
        rs_preset_recall_delta(-2);if(project_active!=78)abort();
        rs_preset_recall_delta(2);if(project_active!=0)abort();
        project_slot=64;if(!project_load_slot())abort();
        if(project_epoch!=epoch)abort();
        project_load();if(project_active!=79||ls_param[LS_BPM]!=95)abort();
        for(int p=0;p<P_COUNT;p++){
            page=p;project_controls=0;project_slot=0;if(!project_load_slot())abort();
            fw_input_t in={0};in.master=800;in.ms=fm1_ms;in.knob[FW_KNOB_PRESET]=1;
            app_frame(&in);if(project_active!=1||ls_param[LS_BPM]!=60)abort();
        }
        puts("PRESETS PASS 64 factory, 16 user, every page, recall read-only");
    }
    if (str_eq(cmd, "presetshow"))printf("PRESET %d %d %u %d\n",project_active,project_slot,project_occupied,ls_param[LS_BPM]);
'''


def generate(root,work):
    host=root/'host/sim.c'
    raw=host.read_text()
    recipe=(HERE/'stage13a_factory.inc').read_text()
    names=re.findall(r'\{"([^"\n]+)",[\d,]+\}',recipe)
    assert len(names)==len(set(names))==64
    # The generator is never part of the native image.
    host.write_text(raw.replace('#include "app.c"','#include "app.c"\n'+recipe).replace('    if (str_eq(cmd, "rdeja"))','    if (str_eq(cmd, "factorydump"))rs_factory_dump();\n    if (str_eq(cmd, "rdeja"))',1))
    try:
        build_host(root,work)
        out=run(root,['factorydump']).stdout
    finally:
        host.write_text(raw)
    rec=re.findall(r'^RSFACT (\d+) ([0-9a-f]+)$',out,re.M)
    assert len(rec)==64 and [int(i) for i,_ in rec]==list(range(64)),out[-2000:]
    blobs=[bytes.fromhex(v) for _,v in rec]
    size=len(blobs[0]);assert len(set(blobs))==64 and all(len(b)==size for b in blobs)
    assert 12+2*size<=3840
    abi=re.search(r'^RSABI ([0-9 ]+)$',out,re.M);assert abi, out[-2000:]
    abi=list(map(int,abi.group(1).split()));assert abi[0]==size and len(abi)==10
    header='\n/* Generated by the host from the pinned project ABI. */\n'
    fields=[('project_t',f) for f in ('orb','drums','mod','extra','r2','orb_gate')]+[('store_t',f) for f in ('le','ls','pat')]
    for i,((t,f),off) in enumerate(zip(fields,abi[1:])):
        header+=f'typedef char rs_factory_abi_{i}[(__builtin_offsetof({t},{f})=={off})?1:-1];\n' 
    header+=f'typedef char rs_factory_project_size[(sizeof(project_t)=={size})?1:-1];\n'
    header+='static const char* const rs_factory_names[64]={'+','.join(json.dumps(n) for n in names)+'};\n'
    header+=f'static const union {{project_t p;uint8_t raw[{size}];}} rs_factory_records[64]={{\n'
    header+=',\n'.join('{.raw={'+','.join(str(x) for x in b)+'}}' for b in blobs)+'\n};\n'
    (work/'factory.json').write_text(json.dumps(dict(names=names,record_size=size,hashes=[hashlib.sha256(b).hexdigest() for b in blobs]),indent=2)+'\n')
    return header


def apply(root,header):
    app=root/'firmware/apps/locus/app.c'
    s=app.read_text()
    for name in ('project_scan','project_load'):
        begin=s.index('static void '+name+'(void)');end=s.index('\n}',begin)+2
        body=s[begin:end];assert body.count('for(unsigned n=0;n<2;n++)')==1,(name,body)
        s=s[:begin]+body.replace('for(unsigned n=0;n<2;n++)','for(unsigned n=0;n<FW_STORE_SLOTS;n++)')+s[end:]
    start=s.index('static int project_save(void)');end=s.index('static void project_load(void)',start)
    s=s[:start]+header+'\n'+PERSIST+s[end:]
    old='project_slot=project_active=(int)(chosen*2u+bank.active);restore_project'
    assert old in s
    s=s.replace(old,'project_slot=project_active=RS_FACTORY_COUNT+(int)(chosen*2u+bank.active);restore_project')
    start=s.index('static void draw_project(void)');end=s.index('\n}',start)+2
    s=s[:start]+DRAW+s[end:]
    start=s.index('    if(page==P_PROJECT){\n        if(in->knob[FW_KNOB_SELECT])');end=s.index('    if (in->pressed & FW_BIT(FW_BTN_PLAY))',start)
    s=s[:start]+INPUT+s[end:]
    signatures=list(re.finditer(r'\bvoid\s+app_frame\s*\(\s*const\s+fw_input_t\s*\*\s*in\s*\)\s*\{',s))
    assert len(signatures)==1, [line for line in s.splitlines() if 'app_frame(' in line]
    old=signatures[0].group(0)
    s=s.replace(old,old+'''\n    /* PRST is global; suppress its old page-local meaning. The same input
       frame still processes MIDI, key releases, buttons and other knobs. */
    fw_input_t recall_input;
    if(in->knob[FW_KNOB_PRESET]){
        rs_preset_recall_delta(in->knob[FW_KNOB_PRESET]);
        recall_input=*in;recall_input.knob[FW_KNOB_PRESET]=0;in=&recall_input;
    }
''')
    # Prime occupancy after boot. Existing boot recall of latest save remains.
    old='    project_load();\n'
    assert s.count(old)==1
    s=s.replace(old,old+'    project_scan();\n')
    # The displaced controls live in SAVE > ALGO. Keep the Sky state visible.
    s=s.replace('"PRESET: ON"','"SKY: ON"').replace('"PRESET: BYPASS"','"SKY: BYPASS"')
    s=s.replace('cv_text(194,59,&FONT_S,"PRST",C_GRAY);','cv_text(194,59,&FONT_O,"SAVE",C_GRAY);')
    app.write_text(s)
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "rdeja"))',HOSTTEST+'    if (str_eq(cmd, "rdeja"))')


def build_host(root,work):
    script=work/'build.sim';script.write_text('frames 1\n')
    subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)


def run(root,lines):
    return subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(lines+['quit'])+'\n',text=True,capture_output=True)


def main(root):
    work=root/'build/stage13a';work.mkdir(parents=True,exist_ok=True)
    prev=json.loads((work/'storage.json').read_text());assert prev['objects']==8
    header=generate(root,work)
    apply(root,header);build_host(root,work)
    out=run(root,['presetcheck']).stdout;print(out);assert 'PRESETS PASS' in out
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    from PIL import Image
    for name,lines in [('factory-library',['knob PRESET 1','frames 2']+tap('SAVE')),('user-library',tap('SAVE')+['knob SELECT 64','frames 2']),('preset-controls',tap('SAVE')+['knob ALGO 1','frames 2'])]:
        run(root,lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    import wave,struct
    peaks={}
    for index in (0,1,6,12,7,41,10,3):
        path=work/('audio-%02d.wav'%index)
        lines=['master 800','frames 10',f'knob PRESET {index+1}','frames 3']
        if index==41:lines+=['key 7 down','key 11 down','key 14 down','frames 200','key 7 up','key 11 up','key 14 up']
        else:lines+=tap('PLAY')+['frames 260']
        run(root,lines+[f'wav {path}'])
        with wave.open(str(path),'rb') as w:pcm=w.readframes(w.getnframes())
        peak=max(abs(x[0]) for x in struct.iter_unpack('<h',pcm));assert peak>10,(index,peak)
        peaks[str(index+1)]=peak
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),factory=64,user=16,recall_read_only=True,global_preset=True,family_audio_peaks=peaks)
    (work/'presets.json').write_text(json.dumps(report,indent=2)+'\n');print(report)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
