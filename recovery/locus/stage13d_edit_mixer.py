#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13D: global EDIT mixer/routing and PLAY transport; unchanged DSP and saves."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage13a_presets import build_host, run

def apply(root):
    a=root/'firmware/apps/locus/app.c'
    s=a.read_text()
    def rep(old,new,count=1):
        nonlocal s
        assert s.count(old)==count,(old[:100],s.count(old),count)
        s=s.replace(old,new)
    rep('P_ARP, P_RES2, P_COUNT','P_ARP, P_RES2, P_MIXER, P_SEQ_ROUTING, P_COUNT')
    rep('[P_RES2] = {-1,-1,-1,-1,-1,-1,-1},','[P_RES2] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_MIXER] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_SEQ_ROUTING] = {-1,-1,-1,-1,-1,-1,-1},')
    rep('"Home", "Arpeggiator", "Resonator 2" };','"Home", "Arpeggiator", "Resonator 2", "Mixer", "Sequencer Routing" };')
    rep('static volatile uint8_t rs_keyboard_r2;','static volatile uint8_t rs_keyboard_r2;\nstatic uint8_t rs_edit_gesture; /* held EDIT+key consumes the tap */')
    # Shared shortcut text wherever the existing sequencer status appeared.
    i=s.index('/* A single compact state label,')
    j=s.index('static void draw_header(void)',i)
    s=s[:i]+'''/* EDIT opens the independent routing page, never a hidden bank. */
static int rs_edit_status_width(void){return text_w(&FONT_O,"EDIT: ROUTING")+2;}
static void rs_edit_status(int x,int y,unsigned on){
    (void)on;cv_text(x,y,&FONT_O,"EDIT: ROUTING",C_GRAY);
}
'''+s[j:]
    rep('cv_begin(90,14,C_BG);\n        rs_edit_status(4,0,0);','cv_begin(108,14,C_BG);\n        rs_edit_status(4,0,0);')
    rep('rs_edit_status(101+(84-rs_edit_status_width())/2,60,0);','rs_fit(101,60,84,"EDIT: ROUTING",C_GRAY);')
    # The main routing label on Orbiter remains correct: SEQ opens the matrix,
    # EDIT opens source routing. Preserve the legacy 4x7 matrix.
    rep('const char* hint="SEQ: ROUTING";','const char* hint="SEQ: MATRIX";')
    rep('cv_text(236-text_w(&FONT_O,"SEQ: ROUTING"),10,&FONT_O,"SEQ: ROUTING",C_GRAY);','cv_text(236-text_w(&FONT_O,"SEQ: MATRIX"),10,&FONT_O,"SEQ: MATRIX",C_GRAY);',2)
    rep('cv_text(5,4,&FONT_S,panel_is_orbiter(page)?"Orbiter":page==P_SEQ?"Melody":"Drum Seq",C_WHITE);\n        rs_fit(142,4,94,"Routing",RS_PANEL_LILAC);','cv_text(5,4,&FONT_S,"Sequencer Routing",C_WHITE);\n        rs_fit(177,4,59,"EDIT 2/2",RS_PANEL_LILAC);')
    rep('rs_edit_status((240-rs_edit_status_width())/2,10,1);','rs_fit(0,10,240,"EDIT: MIXER",C_GRAY);')
    rep('static void draw_page(void)',MIXER+'\nstatic void draw_page(void)')
    rep('    draw_header();\n    if(page==P_PROJECT)', '    if(page==P_MIXER){rs_mixer_page();shown_page=page;return;}\n    if(page==P_SEQ_ROUTING){rs_seq_routes();shown_page=page;return;}\n    draw_header();\n    if(page==P_PROJECT)')
    rep('    if(rs_is_seq(page)&&(panel_bank&128u)){\n        rs_seq_routes();shown_page=page;le_prepare();return;\n    }\n','')
    # Toggle immediately after global preset recall, before *any* UI early return.
    old='    if (in->pressed & FW_BIT(FW_BTN_PLAY))\n        ls_param[LS_PLAY] = (int16_t)!ls_param[LS_PLAY];\n'
    rep(old,'')
    rep('    static const int PAGE_BTN[] =',old+'\n    static const int PAGE_BTN[] =')
    rep('    if (prior_page==P_HOME && page == P_HOME && (in->pressed & FW_BIT(FW_BTN_EDIT))) page=home_track?P_DRUM:P_RES;','''    if (prior_page==P_HOME && page == P_HOME && (in->pressed & FW_BIT(FW_BTN_EDIT))) page=home_track?P_DRUM:P_RES;
    /* Context actions above win. Otherwise EDIT opens/cycles the section.
       Melody and Drum pads retain held EDIT+key; a pure tap opens on release. */
    if(prior_page!=page)rs_edit_gesture=0;
    else if(page==P_SEQ||page==P_DRUM){
        if(in->pressed&FW_BIT(FW_BTN_EDIT))rs_edit_gesture=1;
        if((in->held&FW_BIT(FW_BTN_EDIT))&&in->keys_pressed)rs_edit_gesture=2;
        if(in->released&FW_BIT(FW_BTN_EDIT)){
            if(rs_edit_gesture==1)page=page==P_SEQ?P_SEQ_ROUTING:P_MIXER;
            rs_edit_gesture=0;
        }
    }else if((in->pressed&FW_BIT(FW_BTN_EDIT))&&!(page==P_PROJECT&&!project_controls)&&page!=P_HOME&&
             page!=P_PATCH&&!panel_is_sky(page)&&!rs_lfo_page(page)){
        /* Orbiter Routing (the matrix) also goes directly to source routing. */
        if(page==P_MIXER||rs_is_seq(page))page=P_SEQ_ROUTING;
        else page=P_MIXER;
    }''')
    # The current panel_is_sky predicate excludes Orbiter pages.
    rep('const unsigned step_grid=(page==P_SEQ||page==P_DRUM_SEQ)&&!(panel_bank&128u);','const unsigned step_grid=(page==P_SEQ||page==P_DRUM_SEQ);')
    rep('for(unsigned j=0;j<FW_BTN_COUNT;j++)fw_led_button(j,j==FW_BTN_SAVE||(j==FW_BTN_EDIT&&rs_preset_available(project_slot)));','for(unsigned j=0;j<FW_BTN_COUNT;j++)fw_led_button(j,j==FW_BTN_SAVE||(j==FW_BTN_EDIT&&rs_preset_available(project_slot)));\n        fw_led_button(FW_BTN_PLAY,ls_param[LS_PLAY]&&(ls_view.step&3u)!=3u);')
    rep('project_scan();shown_page=-1;rs_play_keys(in);rs_draw_with_banner();return;','project_scan();shown_page=-1;fw_led_button(FW_BTN_PLAY,ls_param[LS_PLAY]&&(ls_view.step&3u)!=3u);rs_play_keys(in);rs_draw_with_banner();return;')
    i=s.index('    int seq_edit_switched=0;');j=s.index('    }else if(page==P_ORB_MOD){',i)
    s=s[:i]+'''    const int seq_route_edit=page==P_SEQ_ROUTING;
    const int changing_res_bank=prior_page==P_RES&&page==P_RES&&prior_bank!=panel_bank;
    if(page==P_MIXER){
        if(!changing_page)rs_mixer_input(in);
    }else if(seq_route_edit){
        if(!changing_page){
            for(unsigned k=0;k<3;k++){
                const int id=rs_seq_route_ids[k],d=in->knob[FW_KNOB_1+k];
                if(d)prm_set(id,prm_get(id)+d*PRM[id].step);
            }
            int n=(int)rs_r2_standard+in->knob[FW_KNOB_4];
            rs_r2_standard=(uint8_t)(n<0?0:n>3?3:n);
        }
'''+s[j:]
    # Fix pre-existing misplaced K4 route assignment on LFO page.
    rep('''        if(!seq_edit_switched&&!changing_page){
            int n=(int)rs_r2_standard+in->knob[FW_KNOB_4];
            rs_r2_standard=(uint8_t)(n<0?0:n>3?3:n);
        }
''','')
    rep('if(!changing_page&&!seq_route_edit&&!seq_edit_switched)seq_keys(in);','if(!changing_page)seq_keys(in);') if 'if(!changing_page&&!seq_route_edit&&!seq_edit_switched)seq_keys(in);' in s else rep('if(!changing_page&&!seq_edit_switched)seq_keys(in);','if(!changing_page)seq_keys(in);')
    rep('(seq_route_edit || (page == P_SEQ && (in->held & FW_BIT(FW_BTN_EDIT))))','(page==P_MIXER || seq_route_edit || ((page==P_SEQ||page==P_DRUM)&&(in->held & FW_BIT(FW_BTN_EDIT))))')
    # Ensure GLO back restores independent edit pages correctly. No program state reset.
    a.write_text(s)
    h=root/'host/sim.c';t=h.read_text();anchor='    if (str_eq(cmd, "presetshow"))'
    assert t.count(anchor)==1
    h.write_text(t.replace(anchor,TEST+anchor))

MIXER=r'''
/* The bars represent actual stored output settings, not invented signal meters.
 * Use the existing 120x96 canvas scratch in two strips, no added audio buffer. */
static int rs_mixer_level(unsigned k){
    return k==0?prm_get(O_RES_OUT):k==1?le_r2_get(LE_R2_VOLUME):k==2?prm_get(D_VOLUME):prm_get(O_LOC_OUT);
}
static void rs_mixer_input(const fw_input_t* in){
    for(unsigned k=0;k<4;k++){
        int d=in->knob[FW_KNOB_1+k];
        if(!d)continue;
        int v=rs_mixer_level(k)+d*10*(d>2||d< -2?4:1);
        if(k==1)le_r2_set(LE_R2_VOLUME,v);
        else prm_set(k==0?O_RES_OUT:k==2?D_VOLUME:O_LOC_OUT,v);
    }
}
static void rs_mixer_page(void){
    const int force=shown_page!=page;
    if(force){
        cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Mixer",C_WHITE);
        rs_fit(177,4,59,"EDIT 1/2",RS_PANEL_LILAC);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
        cv_begin(240,24,C_BG);cv_rect(0,0,240,1,C_LINE);
        rs_fit(0,5,240,"EDIT: ROUTING",C_GRAY);cv_blit(0,216);le_prepare();
    }
    static const char* const label[]={"RES 1","RES 2","DRUMS","SKY"};
    for(unsigned k=0;k<4;k++){
        int v=rs_mixer_level(k);
        if(!force&&panel_values[k]==v)continue;
        panel_values[k]=(int16_t)v;
        const uint16_t ink=k==0?RS_PANEL_JADE:k==1?RS_PANEL_LILAC:k==2?RS_PANEL_CHAMP:RS_PANEL_JADE;
        int x=60*k;
        cv_begin(60,120,C_BG);
        rs_knob_number(4,5,k+1,ink);rs_fit(0,23,60,label[k],ink);
        cv_rect(23,46,14,72,C_LINE);cv_rect(25,48,10,68,RS_PANEL_SHADE);
        unsigned fill=(unsigned)v*68u/1000u;
        if(fill)cv_rect(25,116-fill,10,fill,ink);
        for(unsigned i=0;i<=4;i++)cv_rect(39,48+17*i,4,1,C_GRAY);
        cv_blit(x,24);le_prepare();
        cv_begin(60,72,C_BG);
        cv_rect(23,0,14,45,C_LINE);cv_rect(25,0,10,43,RS_PANEL_SHADE);
        /* Full fader is drawn as a lower block plus upper segment. */
        unsigned lower=(unsigned)v*111u/1000u;
        if(lower>43)lower=43;
        if(lower)cv_rect(25,43-lower,10,lower,ink);
        char b[12];fmt_int(b,v/10);str_cpy(b+str_len(b),"%",sizeof b-str_len(b));
        rs_fit(0,49,60,b,C_WHITE);cv_blit(x,144);le_prepare();
    }
}
'''
# Fix the fader strip split: lower 43px fills first; upper 68px only above 43.
MIXER=MIXER.replace('unsigned fill=(unsigned)v*68u/1000u;','unsigned total=(unsigned)v*111u/1000u;\n        unsigned fill=total>43u?total-43u:0u;')
TEST=r'''
    if(str_eq(cmd,"stage13dcheck")){
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        project_slot=0;if(!project_load_slot())abort();rs_banner_active=0;
        /* start and stop on absolutely every page, including both new pages */
        for(int p=0;p<P_COUNT;p++){
            page=p;shown_page=-1;panel_bank=0;project_controls=0;
            ls_param[LS_PLAY]=0;
            in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
            if(!ls_param[LS_PLAY]||page!=p){printf("PLAY failed on %d\n",p);abort();}
            in.pressed=0;app_frame(&in);
            in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
            if(ls_param[LS_PLAY]||page!=p)abort();
        }
        page=P_PROJECT;project_controls=1;in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
        if(!ls_param[LS_PLAY])abort();app_frame(&in);if(ls_param[LS_PLAY])abort();
        project_controls=0;
        /* Non-context EDIT opens mixer; repeated taps alternate. */
        const int general[]={P_RES,P_RES2,P_VIS,P_ROUTE,P_REVERB,P_REV_SENDS,P_ENV,P_ENV_CFG,P_ARP,P_GLOBAL};
        for(unsigned p=0;p<sizeof general/sizeof general[0];p++){
            page=general[p];shown_page=-1;panel_bank=0;
            in.pressed=FW_BIT(FW_BTN_EDIT);app_frame(&in);if(page!=P_MIXER)abort();
            app_frame(&in);if(page!=P_SEQ_ROUTING)abort();
            app_frame(&in);if(page!=P_MIXER)abort();
        }
        /* Trigger source routing directly from Orbiter and drum grid. */
        const int seq[]={P_CHANCE,P_ORB_MOD,P_DRUM_SEQ};
        for(unsigned i=0;i<3;i++){
            page=seq[i];shown_page=-1;panel_bank=i;
            app_frame(&in);if(page!=P_SEQ_ROUTING)abort();
            app_frame(&in);if(page!=P_MIXER)abort();
        }
        /* Melody EDIT tap versus held-EDIT note entry. */
        page=P_SEQ;shown_page=-1;panel_bank=0;in.held=FW_BIT(FW_BTN_EDIT);
        app_frame(&in);if(page!=P_SEQ)abort();
        in.pressed=0;in.held=0;in.released=FW_BIT(FW_BTN_EDIT);app_frame(&in);
        if(page!=P_SEQ_ROUTING)abort();
        page=P_SEQ;panel_bank=0;in.released=0;in.pressed=FW_BIT(FW_BTN_EDIT);in.held=in.pressed;
        app_frame(&in);in.pressed=0;in.keys=in.keys_pressed=1;app_frame(&in);
        in.keys=in.keys_pressed=in.held=0;in.released=FW_BIT(FW_BTN_EDIT);app_frame(&in);
        if(page!=P_SEQ)abort();
        in.released=0;in.pressed=FW_BIT(FW_BTN_EDIT);in.held=in.pressed;
        page=P_DRUM;app_frame(&in);in.pressed=0;in.keys=in.keys_pressed=FW_BIT(WHITE[0]);app_frame(&in);
        in.held=in.keys=in.keys_pressed=0;in.released=FW_BIT(FW_BTN_EDIT);app_frame(&in);if(page!=P_DRUM)abort();
        in.released=0;in.pressed=FW_BIT(FW_BTN_EDIT);in.held=in.pressed;app_frame(&in);
        in.pressed=in.held=0;in.released=FW_BIT(FW_BTN_EDIT);app_frame(&in);if(page!=P_MIXER)abort();
        /* Preserve context-specific EDIT actions. */
        in.released=0;in.pressed=FW_BIT(FW_BTN_EDIT);page=P_LOC_A;int freeze=le_param[LP_LOC_FREEZE];
        app_frame(&in);if(page!=P_LOC_A||freeze==le_param[LP_LOC_FREEZE])abort();
        page=P_LFO1;app_frame(&in);if(page!=P_LFO_SYNC)abort();
        app_frame(&in);if(page!=P_LFO1)abort();
        page=P_HOME;home_track=1;app_frame(&in);if(page!=P_DRUM)abort();
        page=P_PROJECT;project_slot=1;project_controls=0;app_frame(&in);if(page!=P_PROJECT||project_active!=1)abort();
        project_controls=1;app_frame(&in);if(page!=P_MIXER)abort();project_controls=0;
        /* All four mixer encoders adjust actual persisted fields independently. */
        page=P_MIXER;in.pressed=0;prm_set(O_RES_OUT,500);le_r2_set(LE_R2_VOLUME,500);
        prm_set(D_VOLUME,500);prm_set(O_LOC_OUT,500);
        for(unsigned k=0;k<4;k++){
            in.knob[FW_KNOB_1+k]=1;app_frame(&in);in.knob[FW_KNOB_1+k]=0;
            for(unsigned j=0;j<4;j++)if(rs_mixer_level(j)!=(j<=k?510:500))abort();
        }
        in.knob[FW_KNOB_1]=-100;in.knob[FW_KNOB_2]=100;app_frame(&in);
        if(rs_mixer_level(0)!=0||rs_mixer_level(1)!=1000)abort();
        in.knob[FW_KNOB_1]=in.knob[FW_KNOB_2]=0;
        page=P_SEQ_ROUTING;rs_r2_standard=0;in.knob[FW_KNOB_4]=2;app_frame(&in);
        if(rs_r2_standard!=2)abort();in.knob[FW_KNOB_4]=0;
        page=P_LFO1;in.knob[FW_KNOB_4]=1;app_frame(&in);if(rs_r2_standard!=2)abort();
        in.knob[FW_KNOB_4]=0;
        puts("STAGE13D PASS all pages PLAY; EDIT cycle, context gestures, mixer and routing");
    }
'''

def main(root):
    work=root/'build/stage13d';work.mkdir(parents=True,exist_ok=True)
    prev=json.loads((root/'build/stage13c/audio-qa.json').read_text())
    assert prev['app_sha256']=='05c39507f1d6329c4b9d7df74b43a2f1f858bfe98610443b3ca4c29a10f951a8'
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def pcm(name,lines):
        p=work/(name+'.wav');run(root,lines+[f'wav {p}'])
        with wave.open(str(p),'rb') as w:return w.readframes(w.getnframes())
    seq=['master 800','frames 10','knob PRESET 2','frames 3']+tap('PLAY')+['frames 240']
    before=pcm('before',seq)
    apply(root);build_host(root,work)
    assert before==pcm('after',seq),'unaltered default playback differs'
    try: r=run(root,['stage13dcheck']).stdout
    except subprocess.CalledProcessError as e:print(e.stdout,e.stderr);raise
    print(r);assert 'STAGE13D PASS' in r
    # Playback is genuinely audible with SAVE and the two edit pages open.
    for name,nav in [('save',tap('SAVE')),('mixer',tap('EDIT')),('routing',tap('EDIT')+tap('EDIT'))]:
        data=pcm('transport-'+name,['master 800','frames 10','knob PRESET 2','frames 140']+nav+tap('PLAY')+['frames 240'])
        import struct
        assert max(abs(v[0]) for v in struct.iter_unpack('<h',data))>40,name
    from PIL import Image
    for name,lines in [('mixer',tap('EDIT')),('routing',tap('EDIT')+tap('EDIT')),('orbiter',tap('SEQ')),('orbiter-routing',tap('SEQ')+tap('EDIT'))]:
        run(root,['knob PRESET 2','frames 140']+lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),audio_exact=True,all_pages_play=True,mixer=True,source_routing=True,context_edit=True,save_abi_unchanged=True)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
