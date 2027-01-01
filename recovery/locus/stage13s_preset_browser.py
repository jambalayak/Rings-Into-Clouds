#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13S: category-only SAVE browser and explicit OCT+ recall.

Keep immutable factory slot IDs and user persistence ABI. Sort a flash-resident
display index, not the records. Global PRST recall remains outside SAVE.
"""
import argparse,json,re,subprocess,sys
from pathlib import Path
from stage13n_safe_presets import GROUPS
from stage13q_grooves import wav
from stage13a_presets import build_host,run
from stage13m2_followup import native
from stage13i_collections import records
from stage13r_package import package_verified

def replace(s,old,new):
    assert s.count(old)==1,(old[:120],s.count(old))
    return s.replace(old,new)

def patch(s):
    m=re.search(r'static const char\* const rs_factory_names\[64\]=\{([^\n]+)\};',s)
    assert m
    names=json.loads('['+m[1]+']')
    order=[slot-1 for slots in GROUPS.values()
           for slot in sorted(slots,key=lambda n:names[n-1].casefold())]
    assert sorted(order)==list(range(64))
    offsets=[0]
    for slots in GROUPS.values():offsets.append(offsets[-1]+len(slots))
    start=s.index('/* Stable slot IDs; category navigation')
    end=s.index('static int rs_preset_recall_delta',start)
    category=s[start:end]
    catmap=re.search(r'static const uint8_t rs_factory_category\[64\]=\{[^\n]+\};',category)[0]
    s=s[:start]+CATEGORY.replace('CATMAP',catmap).replace('ORDER',','.join(map(str,order))).replace('OFFSETS',','.join(map(str,offsets)))+s[end:]
    # Remove the redundant first draw branch, keeping the category list.
    start=s.index('    if(project_controls){',s.index('static void draw_project(void)'))
    end=s.index('\n    if(shown_page==page)return;',start)
    s=s[:start]+s[end:]
    s=replace(s,'char name[24];fmt_int(num,i+1);','char name[24];fmt_int(num,top+k+1);')
    s=replace(s,'"SEL: BROWSE"','"SEL/PRST: BROWSE"')
    s=replace(s,'"EDIT: LOAD"','"OCT+: LOAD"')
    s=replace(s,'"PRST: GLOBAL RECALL"','"OCT+: LOAD SELECTED"')
    # EDIT is the same global Mixer action as on any ordinary page.
    s=replace(s,'&&!(page==P_PROJECT&&!project_controls)&&page!=P_HOME','&&page!=P_HOME')
    s=replace(s,'if(in->knob[FW_KNOB_PRESET]){\n        int recalled=',
                'if(page!=P_PROJECT&&in->knob[FW_KNOB_PRESET]){\n        int recalled=')
    s=replace(s,'if (!panel_is_sky(page)&&(in->pressed & FW_BIT(FW_BTN_OCT_UP))) {',
                'if (page!=P_PROJECT&&!panel_is_sky(page)&&(in->pressed & FW_BIT(FW_BTN_OCT_UP))) {')
    start=s.index('    if(page==P_PROJECT){\n        if(in->knob[FW_KNOB_ALGO])')
    end=s.index('        for(unsigned j=0;j<FW_BTN_COUNT;j++)',start)
    s=s[:start]+INPUT+s[end:]
    s=replace(s,'for(unsigned j=0;j<FW_BTN_COUNT;j++)fw_led_button(j,j==FW_BTN_SAVE||(j==FW_BTN_EDIT&&rs_preset_available(project_slot)));',
                'for(unsigned j=0;j<FW_BTN_COUNT;j++)fw_led_button(j,j==FW_BTN_SAVE||(j==FW_BTN_OCT_UP&&rs_preset_available(project_slot)));')
    # Stage 13F explicitly extinguished the octave LED on both SAVE paths;
    # replace those clears with the current slot availability.
    old='fw_led_button(FW_BTN_PLAY,ls_param[LS_PLAY]&&(ls_view.step&3u)!=3u);fw_led_button(FW_BTN_OCT_UP,0);'
    assert s.count(old)==2,s.count(old)
    s=s.replace(old,'fw_led_button(FW_BTN_PLAY,ls_param[LS_PLAY]&&(ls_view.step&3u)!=3u);fw_led_button(FW_BTN_OCT_UP,rs_preset_available(project_slot));')
    return s,names,order

CATEGORY=r'''
/* Stable record IDs; this flash-only view index groups and sorts factory names. */
static uint8_t project_category;
CATMAP
static const uint8_t rs_factory_order[64]={ORDER};
static const uint8_t rs_category_offsets[6]={OFFSETS};
static const char* const rs_category_names[]={"","Ambient","Cinematic","Gritty","Groove","Synth","User presets"};
static unsigned rs_slot_category(int slot){
    if(slot>=RS_FACTORY_COUNT)return 6;
    return slot>=0?rs_factory_category[slot]:1;
}
static int rs_category_contains(int slot){
    return slot>=0&&slot<RS_PRESET_COUNT&&rs_slot_category(slot)==project_category;
}
static int rs_category_count(void){
    unsigned c=project_category;
    return c==6?RS_USER_COUNT:c>=1&&c<=5?rs_category_offsets[c]-rs_category_offsets[c-1]:0;
}
static int rs_category_slot(int index){
    if(index<0||index>=rs_category_count())return -1;
    return project_category==6?RS_FACTORY_COUNT+index:
        rs_factory_order[rs_category_offsets[project_category-1]+index];
}
static int rs_category_index(int slot){
    for(int i=0;i<rs_category_count();i++)if(rs_category_slot(i)==slot)return i;
    return -1;
}
static void rs_category_sync(void){
    project_category=(uint8_t)rs_slot_category(project_slot);
}
static void rs_category_move(int delta){
    rs_category_sync();
    int c=((int)project_category-1+delta%6+6)%6+1;
    if(c!=project_category){
        project_category=(uint8_t)c;
        project_slot=rs_category_slot(0);
    }
}
static void rs_category_select(int delta){
    rs_category_sync();
    int n=rs_category_count(),i=rs_category_index(project_slot);
    if(n>0&&i>=0&&rs_category_contains(project_slot))project_slot=rs_category_slot(project_clamp(i+delta,0,n-1));
}
'''

INPUT=r'''    if(page==P_PROJECT){
        rs_category_sync();
        if(in->knob[FW_KNOB_ALGO]){
            rs_category_move(in->knob[FW_KNOB_ALGO]);
            project_action=project_result=0;shown_page=-1;
        }
        int delta=in->knob[FW_KNOB_SELECT]+in->knob[FW_KNOB_PRESET];
        if(delta){
            rs_category_select(delta);
            project_action=project_result=0;shown_page=-1;
        }
        if(in->pressed&FW_BIT(FW_BTN_SAVE)){
            if(project_slot<RS_FACTORY_COUNT){
                project_category=6;project_slot=RS_FACTORY_COUNT;
                while(project_slot<RS_PRESET_COUNT-1&&rs_user_occupied(project_slot))project_slot++;
                project_action=0;project_result=3;
            }else if(project_action||!rs_user_occupied(project_slot)){
                project_result=project_save()?1:-1;project_action=0;project_scan();
            }else{project_action=1;project_result=0;}
            shown_page=-1;
        }else if(in->pressed&FW_BIT(FW_BTN_OCT_UP)){
            project_action=0;
            project_result=!rs_preset_available(project_slot)?-3:project_load_slot()?2:-2;
            shown_page=-1;
        }
'''

HOST=r'''
    if(str_eq(cmd,"stage13scheck")){
        unsigned seen[64]={0};
        uint32_t epoch=project_epoch;
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        for(int c=1;c<=6;c++){
            project_category=c;
            int count=rs_category_count();
            if(count<=0)abort();
            for(int n=0;n<count;n++){
                int slot=rs_category_slot(n);
                if(rs_category_index(slot)!=n||!rs_category_contains(slot))abort();
                if(c==6){if(slot!=64+n)abort();}
                else{
                    if(slot<0||slot>=64)abort();
                    seen[slot]++;
                    if(n){
                        const char* a=rs_factory_names[rs_category_slot(n-1)];
                        const char* b=rs_factory_names[slot];
                        while(*a&&*a==*b){a++;b++;}
                        if((unsigned char)*a>=(unsigned char)*b)abort();
                    }
                }
            }
        }
        for(int n=0;n<64;n++)if(seen[n]!=1)abort();
        project_slot=0;if(!project_load_slot())abort();
        page=P_RES;in.pressed=FW_BIT(FW_BTN_SAVE);app_frame(&in);
        if(page!=P_PROJECT||project_category!=rs_slot_category(0))abort();
        in.pressed=0;
        int first=project_category,active=project_active;
        for(int n=0;n<6;n++){
            int c=project_category;
            in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
            if(project_category!=(c%6)+1||!rs_category_contains(project_slot)||project_active!=active)abort();
        }
        if(project_category!=first)abort();
        in.knob[FW_KNOB_ALGO]=-1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        if(project_category!=((first+4)%6)+1)abort();
        project_slot=rs_category_slot(0);
        int s0=project_slot,s1=rs_category_slot(1);
        in.knob[FW_KNOB_SELECT]=1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        if(project_slot!=s1||project_active!=active)abort();
        in.knob[FW_KNOB_PRESET]=-1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        if(project_slot!=s0||project_active!=active)abort();
        /* All factory slots load explicitly, without writes and stop PLAY. */
        for(int n=0;n<64;n++){
            project_slot=n;ls_param[LS_PLAY]=1;
            in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);
            if(page!=P_PROJECT||project_active!=n||ls_param[LS_PLAY]||project_result!=2||project_epoch!=epoch)abort();
            in.pressed=0;app_frame(&in);
        }
        project_slot=64;ls_param[LS_PLAY]=1;
        in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);
        if(project_result!=-3||project_active!=63||!ls_param[LS_PLAY]||project_epoch!=epoch)abort();
        in.pressed=FW_BIT(FW_BTN_EDIT);app_frame(&in);
        if(page!=P_MIXER||project_active!=63||!ls_param[LS_PLAY])abort();
        /* Stage 13H made EDIT an idempotent Mixer shortcut, including
           when it is already on the Mixer. SEQ owns source routing. */
        in.pressed=0;app_frame(&in);
        in.pressed=FW_BIT(FW_BTN_EDIT);app_frame(&in);
        if(page!=P_MIXER||project_active!=63||!ls_param[LS_PLAY])abort();
        /* User save/overwrite protection and load still work. */
        in.pressed=FW_BIT(FW_BTN_SAVE);app_frame(&in);
        if(page!=P_PROJECT)abort();
        app_frame(&in);if(project_slot!=64||project_category!=6||project_result!=3)abort();
        app_frame(&in);if(project_result!=1||!rs_user_occupied(64))abort();
        app_frame(&in);if(project_action!=1)abort();
        in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);
        if(project_action||project_result!=2||project_active!=64)abort();
        /* Global PRST continues recalling outside the SAVE browser. */
        page=P_RES;in.pressed=0;in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
        if(project_active!=0)abort();
        puts("STAGE13S PASS categories A-Z, 64 explicit recalls, empty slot, EDIT mixer, SAVE protection and global PRST");
    }
'''

# Report the exact failed host assertion's source line and live UI state.
# The injected test still aborts on every failed assertion.
DIAGNOSTIC=r'''do { fprintf(stderr,"STAGE13S FAIL line %d: page=%d category=%u selected=%d active=%d result=%d action=%d play=%d epoch=%u\n",
    __LINE__,page,(unsigned)project_category,project_slot,project_active,project_result,project_action,ls_param[LS_PLAY],(unsigned)project_epoch); abort(); } while(0);'''

def main(root):
    work=root/'build/stage13s';work.mkdir(parents=True,exist_ok=True)
    reports={k:json.loads((root/'build'/stage/'verification.json').read_text())
             for k,stage in [('safe_presets','stage13n'),('grooves','stage13q'),('drums','stage13p')]}
    app=root/'firmware/apps/locus/app.c';source=app.read_text()
    new,names,order=patch(source)
    assert records(source)[1]==records(new)[1]
    # Before and after playback via unchanged global preset recall.
    build_host(root,work)
    before=[wav(root,work,i,keys=True)['sha256'] for i in range(1,65)]
    app.write_text(new)
    host=root/'host/sim.c';original=host.read_text()
    anchor='    if (str_eq(cmd, "rdeja"))'
    host.write_text(replace(original,anchor,HOST.replace('abort();', DIAGNOSTIC)+anchor))
    try:
        build_host(root,work)
        try:
            out=run(root,['stage13scheck']).stdout
        except subprocess.CalledProcessError as exc:
            print(exc.stdout or "",exc.stderr or "",flush=True)
            raise
        assert 'STAGE13S PASS' in out,out
        print(out)
        for n in range(6):
            path=work/f'category-{n}.ppm'
            run(root,['btn SAVE','frames 1','btn SAVE up','frames 2',f'knob ALGO {n}','frames 2',f'screen {path}'])
            assert path.stat().st_size>240*240*3
    finally:
        host.write_text(original)
    build_host(root,work)
    after=[wav(root,work,i,keys=True)['sha256'] for i in range(1,65)]
    assert before==after,"Factory PCM changed"
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=6004 and final['pool_free']>=10612,final
    report=dict(final=final,exact_pcm_presets=64,category_order={k:[names[i-1] for i in sorted(v,key=lambda n:names[n-1].casefold())] for k,v in GROUPS.items()},
                stable_slot_ids=True,explicit_oct_load=True,edit_mixer=True,user_slots=16)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
    reports['browser']=report
    rows=[]
    for slot in (38,39):
        v=wav(root,work,slot,7200)
        assert v['clip_samples']==0 and v['peak']>=40 and v['rms']>=3 and v['stereo_difference_rms']>=3 and max(v['window_rms'][-20:])>=3
        rows.append(dict(slot=slot,seconds=108,peak=v['peak'],rms=v['rms'],clip_samples=v['clip_samples'],stereo_difference_rms=v['stereo_difference_rms'],sha256=v['sha256']))
    reports['integrated_grooves']=rows
    (work/'integration-verification.json').write_text(json.dumps(reports,indent=2)+'\n')
    package_verified(root,work,reports,name="RESONANT-SKY-stage13S.fwsc")
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
