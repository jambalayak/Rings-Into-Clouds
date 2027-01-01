#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13H: compact master distortion and exclusive independent R2 sources."""
import argparse, hashlib, importlib.util, json, re, subprocess, sys, wave
from pathlib import Path
from stage13a_presets import build_host, run as host_run

def run(root, lines):
    try:return host_run(root,lines)
    except subprocess.CalledProcessError as e:
        print(lines,e.stdout,e.stderr,flush=True);raise

def rep(s,old,new,count=1):
    assert s.count(old)==count,(old[:90],s.count(old),count)
    return s.replace(old,new)

def block(s,start,end,new):
    a=s.index(start);b=s.index(end,a)
    return s[:a]+new+s[b:]

ROUTES=r'''
/* Order is logical, not encoder order: STR/PIT, STR/PIT, drums.
 * R2 retains the legacy standard-enable bitfield in storage, now a source
 * selector: 1 = Standard, 0 = Orbiter for each path independently. */
static void rs_seq_routes(void){
    const int force=shown_page!=page;
    if(force){
        cv_begin(240,24,C_BG);
        cv_text(5,4,&FONT_S,"Sequencer Routing",C_WHITE);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
        cv_begin(240,16,C_BG);rs_fit(0,1,240,"SEQ: MELODY",C_GRAY);cv_blit(0,224);le_prepare();
    }
    const int v[5]={prm_get(O_STRUM),prm_get(O_PITCH),
        !(rs_r2_standard&1u),!(rs_r2_standard&2u),prm_get(O_DRUM)};
    static const char* const label[]={"R1 STR","R1 PIT","R2 STR","R2 PIT","DRUMS"};
    static const uint8_t knob[]={2,1,4,3,0};
    for(unsigned k=0;k<5;k++){
        if(!force&&panel_values[k]==v[k])continue;
        panel_values[k]=(int16_t)v[k];
        const uint16_t ink=k<2?RS_PANEL_JADE:k<4?RS_PANEL_LILAC:RS_PANEL_CHAMP;
        cv_begin(240,40,C_BG);
        if(knob[k])rs_knob_number(8,5,knob[k],ink);
        else cv_text(4,13,&FONT_T,"SEL",ink);
        rs_dial(39,20,12,v[k],0,k==4?2:1,ink,1);
        rs_fit(65,12,76,label[k],C_HI);
        const char* value=k==4?(v[k]==0?"OFF":v[k]==1?"STANDARD":"ORBITER"):(v[k]==0?"STANDARD":"ORBITER");
        rs_fit(143,12,94,value,RS_PANEL_CHAMP);
        cv_rect(0,39,240,1,C_LINE);
        cv_blit(0,24+k*40);le_prepare();
    }
}
static void rs_seq_route_input(const fw_input_t* in){
    const int id[]={O_PITCH,O_STRUM,O_DRUM};
    const int d[]={in->knob[FW_KNOB_1],in->knob[FW_KNOB_2],in->knob[FW_KNOB_SELECT]};
    for(unsigned k=0;k<3;k++)if(d[k])prm_set(id[k],prm_get(id[k])+d[k]);
    unsigned bits=rs_r2_standard&3u;
    /* Increasing either knob chooses Orbiter, decreasing chooses Standard. */
    if(in->knob[FW_KNOB_3])bits=in->knob[FW_KNOB_3]>0?bits&~2u:bits|2u;
    if(in->knob[FW_KNOB_4])bits=in->knob[FW_KNOB_4]>0?bits&~1u:bits|1u;
    rs_r2_standard=(uint8_t)bits;
}
'''

def apply_app(root):
    p=root/'firmware/apps/locus/app.c';s=p.read_text()
    s=block(s,'static int rs_is_seq(int p)','/* The fourth existing Orbiter bank',ROUTES+'\n')
    s=rep(s,'page == P_ORB_MOD ? P_SEQ : page == P_SEQ ?', 'page == P_ORB_MOD ? P_SEQ_ROUTING : page == P_SEQ_ROUTING ? P_SEQ : page == P_SEQ ?')
    s=rep(s,'page=page==P_SEQ?P_SEQ_ROUTING:P_MIXER;','page=P_MIXER;')
    s=rep(s,'''        /* Orbiter Routing (the matrix) also goes directly to source routing. */
        if(page==P_MIXER||rs_is_seq(page))page=P_SEQ_ROUTING;
        else page=P_MIXER;''','''        page=P_MIXER;''')
    s=block(s,'    }else if(seq_route_edit){','    }else if(page==P_ORB_MOD){','''    }else if(seq_route_edit){
        if(!changing_page)rs_seq_route_input(in);
''')
    s=rep(s,'page == P_CHANCE || page == P_ORB_MOD);','page == P_CHANCE || page == P_ORB_MOD || page == P_SEQ_ROUTING);')
    s=rep(s,'page==P_MIXER || seq_route_edit ||','page==P_MIXER ||')
    s=s.replace('"EDIT: ROUTING"','"EDIT: MIXER"').replace('Otherwise EDIT opens/cycles the section.','Otherwise EDIT opens the mixer.')
    s=rep(s,'rs_edit_status((240-rs_edit_status_width())/2,4,0);','rs_fit(0,4,240,"SEQ: SOURCES",C_GRAY);')
    s=rep(s,'        rs_fit(177,4,59,"EDIT 1/2",RS_PANEL_LILAC);','        rs_fit(177,4,59,"EDIT",RS_PANEL_LILAC);')
    s=rep(s,'rs_fit(0,5,240,"EDIT: MIXER",C_GRAY);cv_blit(0,216);le_prepare();','rs_fit(0,5,240,"SEQ: ORBITER",C_GRAY);cv_blit(0,216);le_prepare();')
    # Keep stored mode 2 = chorus. New mode 4 = distortion; old formant 1
    # becomes bypass and old ensemble 3 maps to its nearest surviving chorus.
    s=rep(s,'rs_r2_standard=p->r2_standard&3u;for(unsigned i=0;i<3;i++)le_mfx_set(i,p->reserved[i]);',
        'rs_r2_standard=p->r2_standard&3u;le_mfx_set(0,p->reserved[0]==3?2:p->reserved[0]);for(unsigned i=1;i<3;i++)le_mfx_set(i,p->reserved[i]);')
    s=rep(s,'switch(mode){case 1:return "FORMANT";case 2:return "CHORUS";case 3:return "ENSEMBLE";default:return "OFF";}',
        'switch(mode){case 2:return "CHORUS";case 4:return "OVERDRIVE";default:return "OFF";}')
    s=rep(s,'le_mfx_set(0,le_mfx_get(0)+in->knob[FW_KNOB_ALGO]);',
        '''int pos=le_mfx_get(0)/2+in->knob[FW_KNOB_ALGO];
        le_mfx_set(0,2*(pos<0?0:pos>2?2:pos));''')
    s=rep(s,'k==0?"MIX":v[4]==1?"VOWEL":"DEPTH"','k==0?"MIX":v[4]==4?"DRIVE":"DEPTH"')
    # Label avoids a false implication that distortion is a modulation effect.
    s=s.replace('"MOD FX 2/2"','"OTHER FX 2/2"').replace('"MOD FX"','"OTHER FX"').replace('"FX: MOD FX BANK"','"FX: OTHER FX BANK"')
    p.write_text(s)

def apply(root):
    apply_app(root)
    q=root/'firmware/apps/locus/locus_seq.c';s=q.read_text()
    # Retain identical Standard dispatch and all explicit four-row assignments.
    # Gate only R2 pitch/strum destinations; R2 continuous CV stays available.
    s=rep(s,'if(p&&(o.t2||((rs_x_clock())','if(!(rs_r2_standard&2u)&&p&&(o.t2||((rs_x_clock())')
    s=rep(s,'if(rs_orb_gate_count(&o,RS_ORB_R2_STR))rs_r2_seq_flags|=1;','if(!(rs_r2_standard&1u)&&rs_orb_gate_count(&o,RS_ORB_R2_STR))rs_r2_seq_flags|=1;')
    q.write_text(s)
    e=root/'firmware/apps/locus/locus_engine.cc';s=e.read_text()
    s=rep(s,'// Compact original master effects. Only one processor is active at a time.',
        '// Master chorus or stereo soft-clipping distortion; reverb remains independent.')
    s=rep(s,'float mix,character,low[3],band[3];','float mix,character;')
    s=rep(s,'memset(line,0,sizeof(line));memset(low,0,sizeof(low));memset(band,0,sizeof(band));','memset(line,0,sizeof(line));')
    s=block(s,'    if(active==1){','      line[head]=','''    if(active==4){
      // Independent channels, bounded symmetric saturation; no feedback.
      // Drive 1..12 gives a gentle low setting and a harder high setting.
      const float gain=1.f+11.f*character;
      const float dl=l*gain,dr=r*gain;
      wl=dl/(1.f+fabsf(dl));wr=dr/(1.f+fabsf(dr));
    }else{
''')
    s=block(s,'      if(active==2){','      head=(head+1)', '''      wl=Tap(560,depth,phase[0]);wr=Tap(560,depth,phase[0]+0x80000000u);
''')
    s=rep(s,'master_fx.control[index]=(uint8_t)std::min(index?100:3,std::max(0,value));',
        'master_fx.control[index]=(uint8_t)(index?std::min(100,std::max(0,value)):(value==2||value==4?value:0));')
    e.write_text(s)
    h=root/'host/sim.c';s=h.read_text()
    s=rep(s,'    if(str_eq(cmd,"stage13gcheck")){',TEST+'\n    if(str_eq(cmd,"stage13gcheck")){')
    h.write_text(s)

TEST=r'''
    if(str_eq(cmd,"stage13hcheck")){
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        const uint32_t seq=FW_BIT(FW_BTN_SEQ),edit=FW_BIT(FW_BTN_EDIT);
        page=P_RES;shown_page=-1;
        const int order[]={P_CHANCE,P_ORB_MOD,P_SEQ_ROUTING,P_SEQ,P_DRUM_SEQ,P_CHANCE};
        for(unsigned k=0;k<6;k++){in.pressed=seq;app_frame(&in);if(page!=order[k])abort();}
        for(int p=0;p<P_COUNT;p++)if(p!=P_PROJECT&&p!=P_PATCH&&p!=P_SEQ&&p!=P_DRUM){
            page=p;shown_page=-1;in.pressed=edit;app_frame(&in);if(page!=P_MIXER)abort();
        }
        page=P_SEQ;in.pressed=in.held=edit;app_frame(&in);if(page!=P_SEQ)abort();
        in.pressed=in.held=0;in.released=edit;app_frame(&in);if(page!=P_MIXER)abort();in.released=0;
        page=P_SEQ_ROUTING;prm_set(O_STRUM,0);prm_set(O_PITCH,0);prm_set(O_DRUM,0);rs_r2_standard=3;
        for(unsigned k=0;k<4;k++){
            in.knob[FW_KNOB_1+k]=1;app_frame(&in);in.knob[FW_KNOB_1+k]=0;
            if(prm_get(O_PITCH)!=1||prm_get(O_STRUM)!=(k>=1)||!!(rs_r2_standard&2)!=(k<2)||!!(rs_r2_standard&1)!=(k<3))abort();
        }
        in.knob[FW_KNOB_SELECT]=2;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        if(prm_get(O_DRUM)!=2)abort();
        for(unsigned k=0;k<4;k++)in.knob[FW_KNOB_1+k]=-1;
        app_frame(&in);for(unsigned k=0;k<4;k++)in.knob[FW_KNOB_1+k]=0;
        if(prm_get(O_STRUM)||prm_get(O_PITCH)||rs_r2_standard!=3||prm_get(O_DRUM)!=2)abort();
        /* Persistent new mode 4, unchanged legacy bit encoding. */
        project_t saved={0};capture_core(&saved.core);capture_extra(&saved);
        for(unsigned m=0;m<5;m++){
            saved.reserved[0]=m;saved.reserved[1]=67;saved.reserved[2]=81;
            saved.r2_standard=m&3;restore_project(&saved);
            if(le_mfx_get(0)!=(m==3?2:m==2||m==4?m:0)||le_mfx_get(1)!=67||le_mfx_get(2)!=81||rs_r2_standard!=(m&3))abort();
        }
        page=P_REV_SENDS;le_mfx_set(0,0);
        in.knob[FW_KNOB_ALGO]=1;app_frame(&in);if(le_mfx_get(0)!=2)abort();
        app_frame(&in);if(le_mfx_get(0)!=4)abort();
        app_frame(&in);if(le_mfx_get(0)!=4)abort();
        in.knob[FW_KNOB_ALGO]=-2;app_frame(&in);if(le_mfx_get(0)!=0)abort();
        in.knob[FW_KNOB_ALGO]=0;le_mfx_set(0,4);le_mfx_set(1,73);le_mfx_set(2,62);rs_r2_standard=2;
        project_slot=64;if(!project_save())abort();le_mfx_set(0,0);rs_r2_standard=0;
        if(!project_load_slot()||le_mfx_get(0)!=4||le_mfx_get(1)!=73||le_mfx_get(2)!=62||rs_r2_standard!=2)abort();
        puts("STAGE13H PASS source UI, encoder mapping, EDIT mixer, FX migration and user save");
    }
    if(str_eq(cmd,"stage13hsource")){
        extern uint32_t lseq_tick(int32_t*,uint8_t*);
        unsigned mask=(unsigned)atoi(a)&3u;
        ls_init();ls_param[LS_CHANCE]=0;ls_param[LS_TRANSPOSE]=0;ls_param[LS_PATTERN]=0;ls_param[LS_BPM]=120;
        ls_pat[0].length=4;
        for(unsigned k=0;k<4;k++){ls_pat[0].step[k].flags=LS_ON;ls_pat[0].step[k].note=36;}
        for(unsigned i=0;i<7;i++)for(unsigned row=0;row<4;row++)rs_orb_set_route(i,row,1);
        rs_orb_set_source(OP_STRUM,0);rs_orb_set_source(OP_PITCH,0);rs_orb_set_source(OP_DRUM,0);
        rs_orb_set_route(1,0,RS_ORB_R2_STR);rs_orb_set_route(4,0,RS_ORB_R2_PIT);
        rs_orb_set_control(OP_RATE,rs_orb_rate_anchor[0]);rs_orb_set_control(OP_STEPS,700);
        rs_r2_standard=mask;ls_clock_mode=0;ls_param[LS_PLAY]=1;++ls_transport_reset;
        unsigned st=0,ot=0,rt=0,rp=0,different=0;
        for(unsigned k=0;k<8000;k++){
            uint32_t old=orb_view.t2,old1=orb_view.t1,old3=orb_view.t3;int32_t note=0;uint8_t drums=0;
            unsigned f=lseq_tick(&note,&drums),std=!!(f&LE_EV_STRUM),orb=orb_view.t2!=old;
            unsigned orb_pitch=orb||old1!=orb_view.t1||old3!=orb_view.t3;
            st+=std;ot+=orb;rt+=!!(rs_r2_seq_flags&1);rp+=!!(rs_r2_seq_flags&2);
            if(!!(rs_r2_seq_flags&1)!=(mask&1?std:orb))abort();
            if(!!(rs_r2_seq_flags&2)!=(mask&2?std:orb_pitch))abort();
            if(rs_r2_seq_flags&2){
                if(mask&2){if(rs_r2_seq_note!=36)abort();}
                else different+=rs_r2_seq_note!=36;
            }
        }
        if(!st||!ot||!rt||!rp||(!(mask&2)&&!different)||st==ot)abort();
        printf("SOURCE PASS %u std=%u orb=%u str=%u pitch=%u\n",mask,st,ot,rt,rp);
    }
'''

# Stable one-based slot, exact name, Mix (%), Drive (%), musical intention.
OVERDRIVE = {
    4: ("Broken Satellites", 24, 35, "Grainy edges on the fragmented strings"),
    11: ("Lunar Machinery", 28, 40, "Mechanical FM bass with a firmer backbeat"),
    13: ("Fractured Memory", 20, 30, "Light grit without obscuring the grain transients"),
    23: ("Wooden Organ", 12, 18, "Gentle tube-like warmth for the organ"),
    30: ("Grain Fossil", 26, 41, "Weathered, tape-like grain coloration"),
    41: ("Solar Pendulum", 20, 27, "Warm edge on repetitive FM pulses"),
    46: ("Neon FM", 23, 38, "Harmonic bite for the played FM arpeggio"),
    50: ("Analog Dawn", 19, 30, "Rounded bass and kick saturation"),
    51: ("Circuit Shuffle", 35, 45, "Crunchier syncopated electronic drums"),
    53: ("Eight Bit Dust", 42, 60, "Strong gritty lo-fi pulses"),
    55: ("Splinter Beat", 31, 46, "Sharper, dense FM percussion"),
    59: ("Magnetic Dust", 36, 55, "Rough metallic texture without losing pitch"),
    61: ("Engine of Dreams", 17, 25, "Subtle glue on the interlocking FM layers"),
}
FX_OFFSET = 1101

def patch_overdrive_presets(root):
    """Change exactly three bytes in selected immutable factory records.
    Guard against stale layouts and preserve old user project migration."""
    app=root/'firmware/apps/locus/app.c'
    s=app.read_text()
    manifest=json.loads((root/'build/stage13e/verification.json').read_text())['presets']
    rows=list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}',s))
    assert len(rows)==len(manifest)==64
    report=[]
    for i,m in reversed(list(enumerate(rows))):
        old=bytes(map(int,m.group(1).split(',')))
        slot=i+1; prior=manifest[i]
        assert len(old)==1184 and prior['slot']==slot
        assert hashlib.sha256(old).hexdigest()==prior['sha256'],slot
        before=list(old[FX_OFFSET:FX_OFFSET+3]);new=bytearray(old)
        if slot in OVERDRIVE:
            name,mix,drive,why=OVERDRIVE[slot]
            assert name==prior['name'] and before==[0,0,50],(slot,before)
            new[FX_OFFSET:FX_OFFSET+3]=bytes([4,mix,drive])
            assert new[:FX_OFFSET]==old[:FX_OFFSET] and new[FX_OFFSET+3:]==old[FX_OFFSET+3:]
            s=s[:m.start(1)]+','.join(map(str,new))+s[m.end(1):]
        else:
            why=''
            assert new==old
        report.append(dict(slot=slot,name=prior['name'],before=before,after=list(new[FX_OFFSET:FX_OFFSET+3]),
            changed=slot in OVERDRIVE,why=why,sha256=hashlib.sha256(new).hexdigest()))
    report.reverse()
    s=rep(s,'static const char* const rs_factory_names[64]=',
        'typedef char rs_overdrive_preset_abi[(__builtin_offsetof(project_t,reserved)==1101)?1:-1];\n'
        'static const char* const rs_factory_names[64]=')
    app.write_text(s)
    host=root/'host/sim.c';s=host.read_text()
    expected=','.join('{%d,%d,%d}'%(2 if p['after'][0]==3 else p['after'][0] if p['after'][0] in (2,4) else 0,
        p['after'][1],p['after'][2]) for p in report)
    test=r'''
    if(str_eq(cmd,"stage13hoverdrive")){
        static const uint8_t expected[64][3]={EXPECTED_FX};
        uint32_t epoch=project_epoch;
        for(int i=0;i<64;i++){
            project_slot=i;if(!project_load_slot())abort();
            for(unsigned k=0;k<3;k++)if(le_mfx_get(k)!=expected[i][k])abort();
        }
        if(epoch!=project_epoch)abort();
        puts("OVERDRIVE PRESETS PASS: 64 factory recall settings, no flash writes");
    }
'''.replace('EXPECTED_FX',expected)
    host.write_text(rep(s,'    if(str_eq(cmd,"stage13hcheck")){',test+'    if(str_eq(cmd,"stage13hcheck")){'))
    return report


def main(root):
    work=root/'build/stage13h';work.mkdir(parents=True,exist_ok=True)
    prev=json.loads((root/'build/stage13g/verification.json').read_text())
    assert prev['app_sha256']=='ed1b26bfaaf345dd072d55645014a25389d6f03baf43c6bd8f1014588c7b19af'
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def pcm(name,mode,drive=50,mix=70):
        p=work/(name+'.wav')
        run(root,['master 800','frames 20',f'mfxset 0 {mode}',f'mfxset 1 {mix}',f'mfxset 2 {drive}','key 7 down','frames 100','key 7 up','frames 120',f'wav {p}'])
        with wave.open(str(p),'rb') as w:return w.readframes(w.getnframes())
    dry=pcm('dry-before',0);chorus=pcm('chorus-before',2)
    apply(root);presets=patch_overdrive_presets(root);build_host(root,work)
    assert dry==pcm('dry-after',0) and chorus==pcm('chorus-after',2),'unaffected audio differs'
    assert dry==pcm('distortion-zero-mix',4,100,0)
    lo=pcm('distortion-low',4,10);hi=pcm('distortion-high',4,100)
    assert lo!=hi and lo!=dry and hi!=dry and hi!=chorus
    from array import array
    for audio in (lo,hi):
        data=array('h',audio);assert max(abs(v) for v in data)>40 and not any(v in (-32768,32767) for v in data)
    print(run(root,['stage13hcheck']).stdout,flush=True)
    result=run(root,['stage13hoverdrive']).stdout;print(result,flush=True);assert 'OVERDRIVE PRESETS PASS' in result
    for i in range(4):
        r=run(root,[f'stage13hsource {i}']).stdout;print(r,flush=True);assert 'SOURCE PASS' in r
    for cmd in ('stage13gcheck','stage13echeck'):
        r=run(root,[cmd]).stdout;print(r,flush=True);assert 'PASS' in r
    from PIL import Image
    for name,lines in [('sources',['frames 5']+tap('SEQ')*3),('master-overdrive',['frames 5']+tap('FX')*4+['knob ALGO 2','frames 3']),('master-chorus',['frames 5']+tap('FX')*4+['knob ALGO 1','frames 3'])]:
        run(root,lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    # Confirm every migrated factory preset remains audible and unclipped.
    from stage13c_factory_qa import stats
    peaks=[]
    for i in range(64):
        p=work/'factory.wav'
        lines=['master 800','frames 10',f'knob PRESET {i+1}','frames 3']
        if 41<=i<=48:
            third=10 if i in (43,45) else 11
            lines+=['key 7 down',f'key {third} down','key 14 down','frames 600','key 7 up',f'key {third} up','key 14 up','frames 140']
        else:lines+=tap('PLAY')+['frames 650']+tap('PLAY')+['frames 90']
        run(root,lines+[f'wav {p}']);v=stats(p)
        assert v['peak']>=40 and v['rms']>=3 and not v['clip_samples'],(i,v)
        presets[i].update(v)
        if i+1 in OVERDRIVE:
            bypass=work/'factory-bypass.wav'
            run(root,lines[:4]+['mfxset 0 0']+lines[4:]+[f'wav {bypass}'])
            dry_stats=stats(bypass)
            assert dry_stats['peak']>=40 and dry_stats['rms']>=3 and not dry_stats['clip_samples'],(i,dry_stats)
            with wave.open(str(p),'rb') as a,wave.open(str(bypass),'rb') as b:
                a.setpos(a.getframerate()//2);b.setpos(b.getframerate()//2)
                assert a.readframes(a.getnframes())!=b.readframes(b.getnframes()),i
            assert 0.5*dry_stats['rms']<=v['rms']<=4.5*dry_stats['rms'],(i,v,dry_stats)
            presets[i]['bypassed_rms']=dry_stats['rms']
            presets[i]['bypassed_peak']=dry_stats['peak']
            print('OVERDRIVE',i+1,presets[i]['name'],v['peak'],v['rms'],'bypassed',dry_stats['rms'],flush=True)
            bypass.unlink()
        peaks.append(v['peak'])
    p.unlink()
    (work/'overdrive-presets.json').write_text(json.dumps(presets,indent=2)+'\n')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8668,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(effects=['REVERB','CHORUS','OVERDRIVE'],dry_exact=True,chorus_exact=True,distortion_distinct=True,
      independent_r2_sources=True,seq_routing_after_orbiter=True,edit_mixer=True,source_order=['R1 STR','R1 PIT','R2 STR','R2 PIT','DRUMS'],
      encoder_order=['K2','K1','K4','K3','SELECT'],user_abi_unchanged=True,factory_rendered=64,factory_min_peak=min(peaks),
      overdrive_presets=len(OVERDRIVE),other_factory_records_unchanged=64-len(OVERDRIVE),
      ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest())
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
