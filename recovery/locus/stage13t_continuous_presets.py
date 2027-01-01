#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13T: one continuous preset order; category jumps, not filters."""
import argparse,array,hashlib,json,math,re,subprocess,sys,wave
from pathlib import Path
from stage13s_preset_browser import replace
from stage13a_presets import build_host,run
from stage13i_collections import records
from stage13c_factory_qa import stats
from stage13m2_followup import native
from stage13r_package import package_verified

NAV=r'''
static const char* const rs_category_short[]={"","AMB","CIN","GRIT","GRV","SYN","USR"};
static int rs_category_count(void){return RS_PRESET_COUNT;}
static int rs_category_slot(int index){
    if(index<0||index>=RS_PRESET_COUNT)return -1;
    return index<RS_FACTORY_COUNT?rs_factory_order[index]:index;
}
static int rs_category_index(int slot){
    if(slot>=RS_FACTORY_COUNT&&slot<RS_PRESET_COUNT)return slot;
    for(int i=0;i<RS_FACTORY_COUNT;i++)if(rs_factory_order[i]==slot)return i;
    return -1;
}
static void rs_category_sync(void){
    project_category=(uint8_t)rs_slot_category(project_slot);
}
static void rs_category_move(int delta){
    rs_category_sync();
    int c=((int)project_category-1+delta%6+6)%6+1;
    project_slot=rs_category_slot(c==6?RS_FACTORY_COUNT:rs_category_offsets[c-1]);
    rs_category_sync();
}
static void rs_category_select(int delta){
    const int n=rs_category_count();
    int i=rs_category_index(project_slot);
    if(i<0)i=0;
    project_slot=rs_category_slot((i+delta%n+n)%n);
    rs_category_sync();
}
'''
RECALL=r'''
static int rs_preset_recall_delta(int32_t delta){
    if(!delta)return 0;
    int old=project_slot,dir=delta>0?1:-1;
    unsigned count=delta>RS_PRESET_COUNT||delta<-RS_PRESET_COUNT?RS_PRESET_COUNT:(unsigned)(delta>0?delta:-delta);
    int index=rs_category_index(project_active);
    if(index<0)index=dir>0?-1:0;
    int selection=-1;
    while(count--){
        do {
            index=(index+dir+RS_PRESET_COUNT)%RS_PRESET_COUNT;
            selection=rs_category_slot(index);
        } while(!rs_preset_available(selection));
    }
    project_slot=selection;project_action=0;
    if(project_load_slot()){rs_category_sync();project_result=2;shown_page=-1;touched=-1;return 1;}
    project_slot=old;rs_category_sync();project_result=-2;project_scan();shown_page=-1;return 0;
}
'''
def patch(s):
    start=s.index('static int rs_category_contains(int slot)')
    end=s.index('static int rs_preset_recall_delta',start)
    s=s[:start]+NAV+s[end:]
    start=s.index('static int rs_preset_recall_delta')
    # Recall function immediately precedes the next top-level declaration.
    end=s.index('\n}',start)+2
    s=s[:start]+RECALL+s[end:]
    # The selected category remains the heading, and each factory row identifies
    # its category so the group boundary is visible even when seven rows overlap.
    s=replace(s,'i<RS_FACTORY_COUNT?"FCT":rs_user_occupied(i)?"SAVED":"EMPTY"',
              'i<RS_FACTORY_COUNT?rs_category_short[rs_slot_category(i)]:rs_user_occupied(i)?"SAVED":"EMPTY"')
    s=replace(s,'"ALGO: GROUP"','"ALGO: JUMP"')
    return s
LOAD=r'''
    if(str_eq(cmd,"stage13tload")){
        project_slot=atoi(a);if(!project_load_slot())abort();
    }
'''
CHECK=r'''
    if(str_eq(cmd,"stage13tcheck")){
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        unsigned seen[RS_PRESET_COUNT]={0};
        for(int i=0;i<RS_PRESET_COUNT;i++){
            int slot=rs_category_slot(i);
            if(slot<0||slot>=RS_PRESET_COUNT||rs_category_index(slot)!=i)abort();
            seen[slot]++;
            if(i>=64&&slot!=i)abort();
            if(i<64&&i&&rs_slot_category(slot)<rs_slot_category(rs_category_slot(i-1)))abort();
        }
        for(int i=0;i<RS_PRESET_COUNT;i++)if(seen[i]!=1)abort();
        uint32_t epoch=project_epoch;
        project_slot=rs_category_slot(0);if(!project_load_slot())abort();
        page=P_RES;in.pressed=FW_BIT(FW_BTN_SAVE);app_frame(&in);
        if(page!=P_PROJECT||project_slot!=rs_category_slot(0))abort();
        in.pressed=0;int active=project_active;
        // PRST and SELECT are two controls for precisely the same full list.
        for(int i=1;i<=RS_PRESET_COUNT;i++){
            in.knob[FW_KNOB_PRESET]=1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
            if(project_slot!=rs_category_slot(i%RS_PRESET_COUNT)||project_active!=active||
               project_category!=rs_slot_category(project_slot)||project_epoch!=epoch)abort();
        }
        for(int i=RS_PRESET_COUNT-1;i>=0;i--){
            in.knob[FW_KNOB_SELECT]=-1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
            if(project_slot!=rs_category_slot(i)||project_active!=active)abort();
        }
        for(int c=2;c<=7;c++){
            in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
            int expected=c==7?1:c;
            if(project_category!=expected||project_slot!=rs_category_slot(expected==6?64:rs_category_offsets[expected-1])||
               project_active!=active||project_epoch!=epoch)abort();
        }
        in.knob[FW_KNOB_ALGO]=-1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        if(project_category!=6||project_slot!=64||project_active!=active)abort();
        in.pressed=FW_BIT(FW_BTN_OCT_UP);ls_param[LS_PLAY]=1;app_frame(&in);
        if(project_result!=-3||project_active!=active||!ls_param[LS_PLAY])abort();
        in.pressed=0;in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);in.pressed=0;
        if(project_active!=rs_category_slot(0)||ls_param[LS_PLAY]||project_result!=2)abort();
        // Global recall: same order on multiple non-SAVE pages, skip empties.
        const int pages[]={P_RES,P_RES2,P_LOC_A,P_SEQ,P_MIXER,P_SCALE};
        for(unsigned p=0;p<sizeof(pages)/sizeof(pages[0]);p++){
            page=pages[p];shown_page=-1;project_slot=rs_category_slot(0);
            if(!project_load_slot())abort();
            for(int i=1;i<=64;i++){
                ls_param[LS_PLAY]=1;in.knob[FW_KNOB_PRESET]=1;
                app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
                if(project_active!=rs_category_slot(i%64)||ls_param[LS_PLAY]||
                   page!=pages[p]||project_epoch!=epoch)abort();
            }
            for(int i=63;i>=0;i--){
                in.knob[FW_KNOB_PRESET]=-1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
                if(project_active!=rs_category_slot(i)||page!=pages[p])abort();
            }
        }
        // Existing occupied user slots join the same order; empty ones skipped.
        project_slot=64;if(!project_save())abort();
        project_slot=71;if(!project_save())abort();
        project_slot=rs_category_slot(63);if(!project_load_slot())abort();
        page=P_RES;in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
        if(project_active!=64)abort();
        app_frame(&in);if(project_active!=71)abort();
        app_frame(&in);if(project_active!=rs_category_slot(0))abort();
        in.knob[FW_KNOB_PRESET]=-1;app_frame(&in);
        if(project_active!=71)abort();
        app_frame(&in);if(project_active!=64)abort();
        app_frame(&in);if(project_active!=rs_category_slot(63))abort();
        in.knob[FW_KNOB_PRESET]=0;
        // Multi-detent movement uses the same view order in both directions.
        project_slot=rs_category_slot(0);if(!project_load_slot())abort();
        in.knob[FW_KNOB_PRESET]=17;app_frame(&in);
        if(project_active!=rs_category_slot(17))abort();
        in.knob[FW_KNOB_PRESET]=-17;app_frame(&in);
        if(project_active!=rs_category_slot(0))abort();
        in.knob[FW_KNOB_PRESET]=0;
        puts("STAGE13T PASS 80 continuous slots, six category jumps, six global pages, user slots and wrap");
    }
'''
DIAG=r'''do {fprintf(stderr,"STAGE13T FAIL line %d page=%d category=%u slot=%d active=%d play=%d result=%d\n",__LINE__,page,(unsigned)project_category,project_slot,project_active,ls_param[LS_PLAY],project_result);abort();}while(0);'''
def audio(root,work,slot,frames=360,keys=True):
    path=work/'audio.wav'
    lines=['master 800','frames 10',f'stage13tload {slot-1}','frames 3',
           'btn PLAY','frames 1','btn PLAY up']
    if keys:lines+=['key 7 down','key 11 down','key 14 down','frames 180','key 7 up','key 11 up','key 14 up','frames 180']
    else:lines += [f'frames {frames}']
    run(root,lines+[f'wav {path}'])
    if frames==7200:v=stats(path)
    else:v={}
    with wave.open(str(path),'rb') as w:
        raw=w.readframes(w.getnframes());v['sha256']=hashlib.sha256(raw).hexdigest()
        if frames==7200:
            assert w.getnchannels()==2 and w.getnframes()>=108*w.getframerate()
            x=array.array('h',raw)
            if sys.byteorder!='little':x.byteswap()
            v['stereo_difference_rms']=math.sqrt(sum((a-b)**2 for a,b in zip(x[::2],x[1::2]))/(len(x)//2))
    path.unlink()
    return v

def main(root):
    work=root/'build/stage13t';work.mkdir(parents=True,exist_ok=True)
    report=json.loads((root/'build/stage13s/integration-verification.json').read_text())
    assert report['browser']['exact_pcm_presets']==64
    app=root/'firmware/apps/locus/app.c';host=root/'host/sim.c'
    source=app.read_text();new=patch(source)
    assert records(source)[1]==records(new)[1]
    assert re.search(r'rs_factory_order\[64\]=\{[^\n]+\};',source)[0]==re.search(r'rs_factory_order\[64\]=\{[^\n]+\};',new)[0]
    original=host.read_text();anchor='    if (str_eq(cmd, "rdeja"))'
    try:
        host.write_text(replace(original,anchor,LOAD+anchor));build_host(root,work)
        before=[audio(root,work,i)['sha256'] for i in range(1,65)]
        app.write_text(new)
        host.write_text(replace(original,anchor,LOAD+CHECK.replace('abort();',DIAG)+anchor));build_host(root,work)
        try:out=run(root,['stage13tcheck']).stdout
        except subprocess.CalledProcessError as e:
            print(e.stdout or '',e.stderr or '',flush=True);raise
        assert 'STAGE13T PASS' in out,out
        print(out,flush=True)
        after=[audio(root,work,i)['sha256'] for i in range(1,65)]
        assert before==after,"factory PCM mismatch"
        rows=[]
        for slot in (38,39):
            v=audio(root,work,slot,7200,False)
            assert v['clip_samples']==0 and v['peak']>=40 and v['rms']>=3 and v['stereo_difference_rms']>=3 and max(v['window_rms'][-20:])>=3
            rows.append(dict(slot=slot,seconds=108,peak=v['peak'],rms=v['rms'],clip_samples=v['clip_samples'],stereo_difference_rms=v['stereo_difference_rms'],sha256=v['sha256']))
        for c in range(6):
            path=work/f'group-{c}.ppm'
            run(root,['btn SAVE','frames 1','btn SAVE up','frames 2',f'knob ALGO {c}','frames 2',f'screen {path}'])
            assert path.stat().st_size>240*240*3
    finally:host.write_text(original)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    baseline=report['browser']['final']
    assert final['ram_free']>=baseline['ram_free'] and final['pool_free']>=baseline['pool_free'],final
    report['browser'].update(final=final,exact_pcm_presets=64,continuous_order=True,visible_slots=80,
        global_pages_tested=6,category_jumps=True,global_skips_empty_user_slots=True,
        save_explicit_load=True,stable_slot_ids=True)
    report['integrated_grooves']=rows
    (work/'verification.json').write_text(json.dumps(report['browser'],indent=2)+'\n')
    (work/'integration-verification.json').write_text(json.dumps(report,indent=2)+'\n')
    package_verified(root,work,report,name="RESONANT-SKY-stage13T.fwsc")

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
