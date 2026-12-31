#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13F: LFO hold settings, Sky OCT+ freeze and unified Master FX.
All audio parameters, record layout and factory sounds retain Stage 13E."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage13a_presets import build_host, run

def apply(root):
    a=root/'firmware/apps/locus/app.c'
    s=a.read_text()
    def rep(old,new,count=1):
        nonlocal s
        assert s.count(old)==count,(old[:120],s.count(old),count)
        s=s.replace(old,new)
    rep('static int rs_lfo_page(int p){return (p>=P_LFO1&&p<=P_LFO4)||p==P_LFO_SYNC;}',
        '''static int rs_lfo_page(int p){return (p>=P_LFO1&&p<=P_LFO4)||p==P_LFO_SYNC;}
static uint32_t rs_lfo_press_ms;
static uint8_t rs_lfo_gesture; /* 0 idle, 1 pending tap, 2 hold consumed */
static void rs_lfo_button(const fw_input_t* in){
    const uint32_t bit=FW_BIT(FW_BTN_LFO);
    if(in->pressed&bit){rs_lfo_press_ms=in->ms;rs_lfo_gesture=1;}
    if(rs_lfo_gesture==1&&(in->ms-rs_lfo_press_ms)>=450u&&((in->held|in->released)&bit)){
        if(page>=P_LFO1&&page<=P_LFO4)mod_lfo_selected=(uint8_t)(page-P_LFO1);
        page=P_LFO_SYNC;rs_lfo_gesture=2;
    }
    if(in->released&bit){
        if(rs_lfo_gesture==1){
            if(page==P_LFO_SYNC)page=P_LFO1+mod_lfo_selected;
            else page=page>=P_LFO1&&page<P_LFO4?page+1:P_LFO1;
            mod_lfo_selected=(uint8_t)(page-P_LFO1);
        }
        rs_lfo_gesture=0;
    }
}''')
    rep('''    if(in->pressed&FW_BIT(FW_BTN_LFO)){
        if(page==P_LFO_SYNC)page=P_LFO1+((mod_lfo_selected+1u)&3u);
        else page=page>=P_LFO1&&page<P_LFO4?page+1:P_LFO1;
    }
    if(in->pressed&FW_BIT(FW_BTN_EDIT)){
        if(page>=P_LFO1&&page<=P_LFO4){mod_lfo_selected=(uint8_t)mod_lfo_index();page=P_LFO_SYNC;}
        else if(page==P_LFO_SYNC)page=P_LFO1+mod_lfo_selected;
    }''','''    /* Short LFO taps select the next LFO on release. A hold opens settings
       for the current/last selected LFO once, without cycling the selection. */
    if(prior_page!=page)rs_lfo_gesture=0;
    rs_lfo_button(in);''')
    # Cancel an unfinished LFO hold if a different navigation action takes over.
    rep('    ++ls_view.arp_epoch;RING_PUBLISH();\n    if(page==P_RES||page==P_RES2)', '''    if(prior_page!=page&&!rs_lfo_page(page))rs_lfo_gesture=0;
    ++ls_view.arp_epoch;RING_PUBLISH();
    if(page==P_RES||page==P_RES2)''')
    rep('    rs_fit(78,4,158,mod_full?"ROUTES FULL":v,RS_PANEL_LILAC);',
        '''    cv_text(40,6,&FONT_O,mode==2?"LFO: BACK":"HOLD: SET",C_GRAY);
    rs_fit(115,4,121,mod_full?"ROUTES FULL":v,RS_PANEL_LILAC);''')
    rep('flags&1?"EDIT: FROZEN":"EDIT: FREEZE"','flags&1?"OCT+: FROZEN":"OCT+: FREEZE"')
    rep('''    /* EDIT is Sky Freeze only on the FX page; sequencer EDIT stays intact. */
    if (prior_page==page && panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_EDIT)))''',
        '''    /* Sky alone consumes OCT+ for freeze; no octave change on this press. */
    if (prior_page==page && panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_OCT_UP)))''')
    rep('page!=P_PATCH&&!panel_is_sky(page)&&!rs_lfo_page(page)){','page!=P_PATCH){')
    rep('    if (in->pressed & FW_BIT(FW_BTN_OCT_UP)) {','    if (!panel_is_sky(page)&&(in->pressed & FW_BIT(FW_BTN_OCT_UP))) {')
    rep('''    fw_led_button(FW_BTN_EDIT, (panel_is_sky(page) && le_param[LP_LOC_FREEZE]) ||
                  (page==P_MIXER || seq_route_edit || ((page==P_SEQ||page==P_DRUM)&&(in->held & FW_BIT(FW_BTN_EDIT)))));''',
        '''    fw_led_button(FW_BTN_OCT_UP, panel_is_sky(page)&&le_param[LP_LOC_FREEZE]);
    fw_led_button(FW_BTN_EDIT, page==P_MIXER || seq_route_edit || ((page==P_SEQ||page==P_DRUM)&&(in->held & FW_BIT(FW_BTN_EDIT))));''')
    # SAVE's early return must not leave the Sky freeze LED stuck.
    rep('fw_led_button(FW_BTN_PLAY,ls_param[LS_PLAY]&&(ls_view.step&3u)!=3u);','fw_led_button(FW_BTN_PLAY,ls_param[LS_PLAY]&&(ls_view.step&3u)!=3u);fw_led_button(FW_BTN_OCT_UP,0);',2)
    start=s.index('static void rs_mfx_page(void){')
    end=s.index('\n\n/* The bars represent',start)
    s=s[:start]+MFX+s[end:]
    # Custom panels own their complete headers, not the generic transport header.
    rep('    if(page==P_REV_SENDS){rs_mfx_page();shown_page=page;return;}\n','')
    rep('    if(rs_lfo_page(page)){rs_lfo_dashboard();shown_page=page;return;}\n','')
    rep('    if(panel_is_sky(page)){draw_sky_panel();shown_page=page;le_prepare();return;}\n','')
    rep('    draw_header();\n    if(page==P_PROJECT)', '''    if(page==P_REVERB||page==P_REV_SENDS){rs_mfx_page();shown_page=page;return;}
    if(rs_lfo_page(page)){rs_lfo_dashboard();shown_page=page;return;}
    if(panel_is_sky(page)){draw_sky_panel();shown_page=page;le_prepare();return;}
    draw_header();
    if(page==P_PROJECT)''')
    rep('''    }else if(page==P_REV_SENDS){
        if(!changing_page){
            le_mfx_set(0,le_mfx_get(0)+in->knob[FW_KNOB_ALGO]);
            le_mfx_set(1,le_mfx_get(1)+in->knob[FW_KNOB_1]);
            le_mfx_set(2,le_mfx_get(2)+in->knob[FW_KNOB_2]);
        }''','''    }else if(page==P_REVERB||page==P_REV_SENDS){
        if(!changing_page)rs_mfx_input(in);''')
    a.write_text(s)
    h=root/'host/sim.c';raw=h.read_text();anchor='    if (str_eq(cmd, "presetshow"))'
    assert raw.count(anchor)==1
    h.write_text(raw.replace(anchor,TEST+anchor))

MFX=r'''
/* Both logical banks show precisely the same panel. Reuse the old page IDs
 * so FX navigation, global PLAY, GLO and the persisted ABI remain unchanged.
 * Six actual controls; ALGO selects the one existing master modulation mode.
 */
static const uint8_t rs_mfx_reverb_ids[]={G_MASTER_ENABLE,G_MASTER_DECAY,G_MASTER_AMOUNT,D_SEND};
static void rs_mfx_input(const fw_input_t* in){
    if(page==P_REVERB){
        for(unsigned k=0;k<4;k++){
            const int id=rs_mfx_reverb_ids[k],d=in->knob[FW_KNOB_1+k];
            if(d)prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));
        }
    }else{
        le_mfx_set(0,le_mfx_get(0)+in->knob[FW_KNOB_ALGO]);
        le_mfx_set(1,le_mfx_get(1)+in->knob[FW_KNOB_1]);
        le_mfx_set(2,le_mfx_get(2)+in->knob[FW_KNOB_2]);
    }
}
static void rs_mfx_label(int x,int y,int w,const char* label,uint16_t ink){
    const int tw=text_w(&FONT_O,label);
    if(tw<=w)cv_text(x+(w-tw)/2,y,&FONT_O,label,ink);
}
static void rs_mfx_page(void){
    const int force=shown_page!=page,rev=page==P_REVERB;
    int v[7];for(unsigned k=0;k<4;k++)v[k]=prm_get(rs_mfx_reverb_ids[k]);
    for(unsigned k=0;k<3;k++)v[4+k]=le_mfx_get(k);
    unsigned dirty=force;
    for(unsigned k=0;k<7;k++){dirty|=panel_values[k]!=v[k];panel_values[k]=(int16_t)v[k];}
    if(!dirty)return;
    cv_begin(240,24,C_BG);
    cv_text(5,4,&FONT_S,"Master FX",C_WHITE);
    const char* bank=rev?"REVERB 1/2":"MOD FX 2/2";
    cv_text(235-text_w(&FONT_O,bank),6,&FONT_O,bank,RS_PANEL_LILAC);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    /* Four reverb encoders remain grouped. All dial/value geometry is fixed. */
    cv_begin(240,85,C_BG);
    cv_text(5,2,&FONT_O,"REVERB",sky_ink(RS_PANEL_JADE,rev));
    static const char* const label[]={"WET/DRY","DECAY","RES SEND","DRM SEND"};
    for(unsigned k=0;k<4;k++){
        int x=60*k;char b[20];
        if(rev)rs_knob_number(x+2,32,k+1,RS_PANEL_JADE);
        rs_mfx_label(x,17,60,label[k],sky_ink(C_HI,rev));
        const prm_t* p=&PRM[rs_mfx_reverb_ids[k]];
        sky_dial(x+30,46,15,v[k],p,rev);
        prm_text(b,rs_mfx_reverb_ids[k],v[k]);
        rs_mfx_label(x,67,60,b,sky_ink(C_WHITE,rev));
    }
    cv_rect(0,84,240,1,C_LINE);cv_blit(0,24);le_prepare();
    cv_begin(240,107,C_BG);
    cv_text(5,3,&FONT_O,"MOD FX",sky_ink(RS_PANEL_JADE,!rev));
    const char* mode=rs_mfx_name(v[4]);
    cv_text(94,3,&FONT_O,"ALGO",sky_ink(RS_PANEL_JADE,!rev));
    cv_text(235-text_w(&FONT_O,mode),3,&FONT_O,mode,sky_ink(RS_PANEL_LILAC,!rev));
    static const prm_t range={.lo=0,.hi=100};
    for(unsigned k=0;k<2;k++){
        int x=120*k;char b[12];fmt_int(b,v[5+k]);
        if(!rev)rs_knob_number(x+22,39,k+1,RS_PANEL_LILAC);
        rs_mfx_label(x,21,120,k==0?"MIX":v[4]==1?"VOWEL":"DEPTH",sky_ink(C_HI,!rev));
        sky_dial(x+60,56,19,v[5+k],&range,!rev);
        rs_mfx_label(x,83,120,b,sky_ink(C_WHITE,!rev));
    }
    cv_rect(0,106,240,1,C_LINE);cv_blit(0,109);le_prepare();
    cv_begin(240,24,C_BG);
    rs_mfx_label(0,5,240,rev?"FX: MOD FX BANK":"FX: SKY",C_GRAY);
    cv_blit(0,216);le_prepare();
}
'''

TEST=r'''
    if(str_eq(cmd,"stage13fcheck")){
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        const uint32_t lfo=FW_BIT(FW_BTN_LFO),edit=FW_BIT(FW_BTN_EDIT),oct=FW_BIT(FW_BTN_OCT_UP),fx=FW_BIT(FW_BTN_FX);
        project_slot=0;if(!project_load_slot())abort();rs_banner_active=0;
        /* All LFOs, short tap cycles on release, hold stays on same source. */
        for(int i=0;i<4;i++){
            page=P_LFO1+i;shown_page=-1;panel_bank=0;
            in.ms+=500;in.pressed=in.held=lfo;app_frame(&in);
            if(page!=P_LFO1+i)abort();
            in.pressed=0;in.ms+=449;app_frame(&in);if(page!=P_LFO1+i)abort();
            in.ms++;app_frame(&in);if(page!=P_LFO_SYNC||mod_lfo_index()!=i)abort();
            in.ms+=700;app_frame(&in);if(page!=P_LFO_SYNC)abort();
            in.held=0;in.released=lfo;app_frame(&in);if(page!=P_LFO_SYNC)abort();
            in.released=0;in.pressed=in.held=lfo;in.ms+=40;app_frame(&in);
            in.pressed=in.held=0;in.released=lfo;in.ms+=60;app_frame(&in);
            if(page!=P_LFO1+i)abort();
            in.released=0;in.pressed=in.held=lfo;in.ms+=40;app_frame(&in);
            in.pressed=in.held=0;in.released=lfo;in.ms+=60;app_frame(&in);
            if(page!=P_LFO1+((i+1)&3))abort();
            in.released=0;
        }
        page=P_RES;in.pressed=in.held=lfo;in.ms+=50;app_frame(&in);
        in.pressed=0;in.ms+=450;app_frame(&in);if(page!=P_LFO_SYNC||mod_lfo_index()!=0)abort();
        in.held=0;in.released=lfo;app_frame(&in);in.released=0;
        /* EDIT now opens mixer from all four generators, the settings and Sky,
           then cycles routing. Freeze must not change on EDIT. */
        const int general[]={P_LFO1,P_LFO2,P_LFO3,P_LFO4,P_LFO_SYNC,P_LOC_A,P_LOC_B,P_REVERB,P_REV_SENDS};
        for(unsigned j=0;j<sizeof general/sizeof general[0];j++){
            page=general[j];shown_page=-1;int freeze=le_param[LP_LOC_FREEZE];
            in.pressed=edit;app_frame(&in);if(page!=P_MIXER||le_param[LP_LOC_FREEZE]!=freeze)abort();
            app_frame(&in);if(page!=P_SEQ_ROUTING)abort();
        }
        in.pressed=0;
        for(int p=P_LOC_A;p<=P_LOC_B;p++){
            page=p;shown_page=-1;panel_bank=p==P_LOC_B;key_oct=0;
            le_param[LP_LOC_FREEZE]=0;
            in.pressed=in.held=oct;app_frame(&in);
            if(!le_param[LP_LOC_FREEZE]||key_oct!=0)abort();
            in.pressed=0;in.ms+=600;app_frame(&in);
            if(!le_param[LP_LOC_FREEZE]||key_oct!=0)abort();
            in.held=0;in.released=oct;app_frame(&in);in.released=0;
            in.pressed=oct;app_frame(&in);
            if(le_param[LP_LOC_FREEZE]||key_oct!=0)abort();
        }
        page=P_ENV;in.pressed=oct;app_frame(&in);if(key_oct!=1)abort();
        /* Exact previous reverb/other FX control mapping and inactive banks. */
        page=P_LOC_B;panel_bank=1;in.pressed=fx;app_frame(&in);if(page!=P_REVERB)abort();
        in.pressed=0;for(unsigned k=0;k<4;k++)prm_set(rs_mfx_reverb_ids[k],500);
        le_mfx_set(0,1);le_mfx_set(1,40);le_mfx_set(2,50);
        for(unsigned k=0;k<4;k++)in.knob[FW_KNOB_1+k]=1;
        in.knob[FW_KNOB_ALGO]=1;app_frame(&in);
        for(unsigned k=0;k<4;k++)if(prm_get(rs_mfx_reverb_ids[k])!=510)abort();
        if(le_mfx_get(0)!=1||le_mfx_get(1)!=40||le_mfx_get(2)!=50)abort();
        in.pressed=fx;app_frame(&in);if(page!=P_REV_SENDS)abort();
        if(le_mfx_get(0)!=1||le_mfx_get(1)!=40||le_mfx_get(2)!=50)abort();
        in.pressed=0;app_frame(&in);
        if(le_mfx_get(0)!=2||le_mfx_get(1)!=41||le_mfx_get(2)!=51)abort();
        for(unsigned k=0;k<4;k++)if(prm_get(rs_mfx_reverb_ids[k])!=510)abort();
        in.pressed=fx;app_frame(&in);if(page!=P_LOC_A)abort();
        in.pressed=0;in.knob[FW_KNOB_ALGO]=0;
        for(unsigned k=0;k<4;k++)in.knob[FW_KNOB_1+k]=0;
        /* Global PLAY still toggles on every logical page. */
        for(int p=0;p<P_COUNT;p++){
            page=p;shown_page=-1;panel_bank=0;project_controls=0;
            ls_param[LS_PLAY]=0;in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
            if(!ls_param[LS_PLAY]||page!=p)abort();
            app_frame(&in);if(ls_param[LS_PLAY]||page!=p)abort();
        }
        puts("STAGE13F PASS LFO tap/hold, EDIT routing, Sky OCT+ freeze, both master banks, global PLAY");
    }
'''

def main(root):
    work=root/'build/stage13f';work.mkdir(parents=True,exist_ok=True)
    previous=json.loads((root/'build/stage13e/verification.json').read_text())
    assert previous['app_sha256']=='7f634f27153cb535976a94ec2acbf713240aa404c46d87a73a044e88fadd072f'
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def pcm(name,lines):
        p=work/(name+'.wav');run(root,lines+[f'wav {p}'])
        with wave.open(str(p),'rb') as w:return w.readframes(w.getnframes())
    seq=['master 800','frames 10','knob PRESET 3','frames 3']+tap('PLAY')+['frames 240']
    before=pcm('before',seq)
    apply(root);build_host(root,work)
    assert before==pcm('after',seq),'audio changed'
    for cmd in ('stage13fcheck','stage13echeck'):
        try: result=run(root,[cmd]).stdout
        except subprocess.CalledProcessError as e:print(e.stdout,e.stderr);raise
        print(result);assert 'PASS' in result
    from PIL import Image
    setup=['knob PRESET 3','frames 140']
    nav=setup+tap('FX')+tap('FX')+tap('FX')
    screens=[('master-reverb',nav),('master-modfx',nav+tap('FX')),
             ('sky-freeze',setup+tap('FX')+tap('OCT+')),
             ('lfo-settings',setup+tap('LFO')+['btn LFO','frames 32','btn LFO up','frames 2']),
             ('lfo-edit-mixer',setup+tap('LFO')+tap('EDIT'))]
    for name,lines in screens:
        run(root,lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=previous['pool_free']
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(lfo_hold_ms=450,oct_plus_freeze=True,edit_mixer=True,master_fx_banks=2,all_pages_play=True,
                audio_exact=True,presets_unchanged=True,user_abi_unchanged=True,ram_free=ram,pool_free=pool,
                flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest())
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
