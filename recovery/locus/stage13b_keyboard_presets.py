#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Keep the last Resonator selected, show a timed recall banner, verify factory drum patches."""
import argparse, hashlib, importlib.util, json, subprocess, sys
from pathlib import Path
from stage13a_presets import build_host, run
from stage13a_storage import replace

def apply(root):
    p=root/'firmware/apps/locus/app.c'
    replace(p,'static int page = P_RES, page_back = P_RES;','''static int page = P_RES, page_back = P_RES;
/* Performance focus is independent of the visible UI and preset recall. */
static volatile uint8_t rs_keyboard_r2;
static uint8_t rs_banner_active;
static uint32_t rs_banner_start;''')
    replace(p,'    /* No write_bank here: preset browsing must not wear flash. */\n    project_active=project_slot;',
            '''    /* No write_bank here: preset browsing must not wear flash. */
    project_active=project_slot;
    rs_banner_start=fm1_ms;rs_banner_active=1;''')
    replace(p,'/* ---- the keys */','''/* Temporarily replace the page header; no stale fields or permanent layout
 * changes. Invalidate the page once when the 2s window expires. */
static void rs_banner_expire(void){
    if(rs_banner_active&&(uint32_t)(fm1_ms-rs_banner_start)>=2000u){
        rs_banner_active=0;shown_page=-1;
    }
}
static void rs_banner_draw(void){
    if(!rs_banner_active||project_active<0)return;
    char name[24];
    if(project_active<RS_FACTORY_COUNT)str_cpy(name,rs_factory_names[project_active],sizeof name);
    else{str_cpy(name,"User ",sizeof name);fmt_int(name+5,project_active-RS_FACTORY_COUNT+1);}
    cv_begin(240,24,C_BG);
    cv_text((240-text_w(&FONT_S,name))/2,4,&FONT_S,name,RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
}
static void rs_draw_with_banner(void){
    rs_banner_expire();draw_page();rs_banner_draw();
}

/* ---- the keys */''')
    replace(p,'if(page==P_RES2){le_r2_event(n<0?0:n>127?127:n,1);return;}','if(rs_keyboard_r2){le_r2_event(n<0?0:n>127?127:n,1);return;}')
    replace(p,'/* Stage 10M: SLOOP press-to-set','''/* Send new key presses to the selected engine; R1 retains the existing
 * arpeggiator path, R2 retains its direct keyboard path. */
static void rs_play_keys(const fw_input_t* in){
    if(ls_param[LS_CHANCE]&&!rs_keyboard_r2)return;
    for(unsigned k=0;k<FW_KEYS;k++)if(in->keys_pressed&FW_BIT(k))play_key(k);
}

/* Stage 10M: SLOOP press-to-set''')
    replace(p,'''        if (type == 0x90u && m.d2&&!ls_param[LS_CHANCE])
            le_event(LE_EV_STRUM | (keys_grain ? LE_EV_GRAIN : 0u) | (m.d2 >= 100u ? LE_EV_ACCENT : 0u), m.d1);''','''        if(type==0x90u&&m.d2&&(rs_keyboard_r2||!ls_param[LS_CHANCE])){
            if(rs_keyboard_r2)le_r2_event(m.d1,1);
            else le_event(LE_EV_STRUM | (keys_grain ? LE_EV_GRAIN : 0u) | (m.d2 >= 100u ? LE_EV_ACCENT : 0u), m.d1);
        }''')
    replace(p,'int ls_arp_collect(uint32_t mask[4]){\n    unsigned epoch=ls_view.arp_epoch;','''int ls_arp_collect(uint32_t mask[4]){
    if(rs_keyboard_r2)return 1; /* R2 uses direct keys, never also R1 ARP. */
    unsigned epoch=ls_view.arp_epoch;''')
    replace(p,'return epoch==ls_view.arp_epoch;','return epoch==ls_view.arp_epoch&&!rs_keyboard_r2;')
    # Publish focus after all navigation, before MIDI or keyboard processing.
    replace(p,'''    ++ls_view.arp_epoch;RING_PUBLISH();
    const unsigned midi_onset=midi_in();
    RING_PUBLISH();++ls_view.arp_epoch;
    mod_flush();
    frame_n++;''','''    mod_flush();
    frame_n++;''')
    replace(p,'''    const unsigned musical_keys=page!=P_RES2&&page!=P_PROJECT&&page!=P_DRUM&&page!=P_DRUM_SEQ&&page!=P_SEQ&&!(in->pressed&FW_BIT(FW_BTN_SAVE));
    ls_view.arp_keys=(musical_keys?in->keys&0x07ffffffu:0u)|((uint32_t)(key_oct+2)<<27);
    le_mod_keys((musical_keys&&in->keys)||rs_midi_keys_gate(&midi_keys),
                (musical_keys&&in->keys_pressed)||midi_onset);''','''    ++ls_view.arp_epoch;RING_PUBLISH();
    if(page==P_RES||page==P_RES2)rs_keyboard_r2=(page==P_RES2);
    const unsigned midi_onset=midi_in();
    const unsigned step_grid=(page==P_SEQ||page==P_DRUM_SEQ)&&!(panel_bank&128u);
    const unsigned drum_audition=page==P_DRUM&&(in->held&FW_BIT(FW_BTN_EDIT));
    const unsigned musical_keys=!rs_keyboard_r2&&!step_grid&&!drum_audition;
    ls_view.arp_keys=(musical_keys?in->keys&0x07ffffffu:0u)|((uint32_t)(key_oct+2)<<27);
    RING_PUBLISH();++ls_view.arp_epoch;
    le_mod_keys(!rs_keyboard_r2&&((musical_keys&&in->keys)||rs_midi_keys_gate(&midi_keys)),
                !rs_keyboard_r2&&((musical_keys&&in->keys_pressed)||midi_onset));''')
    replace(p,'        fw_leds_keys(0);draw_page();return;','        rs_play_keys(in);fw_leds_keys(in->keys);rs_draw_with_banner();return;')
    replace(p,'        project_scan();shown_page=-1;draw_page();return;','        project_scan();shown_page=-1;rs_play_keys(in);rs_draw_with_banner();return;')
    replace(p,'''    if (page==P_SEQ||page==P_DRUM_SEQ){
        if(!changing_page&&!seq_route_edit&&!seq_edit_switched)seq_keys(in);
    }
    else if (page == P_DRUM) {
        for (uint32_t lane=0;lane<8;++lane)
            if (in->keys_pressed & FW_BIT(WHITE[lane])) le_drum_hit(lane, 110);
    } else {
        uint32_t k;
        for (k = 0; k < FW_KEYS; k++)
            if ((in->keys_pressed & FW_BIT(k))&&(!ls_param[LS_CHANCE]||page==P_RES2))
                play_key(k);
    }''','''    if((page==P_SEQ||page==P_DRUM_SEQ)&&!seq_route_edit){
        if(!changing_page&&!seq_edit_switched)seq_keys(in);
    }else if(drum_audition){
        for(uint32_t lane=0;lane<8;++lane)
            if(in->keys_pressed&FW_BIT(WHITE[lane]))le_drum_hit(lane,110);
    }else rs_play_keys(in);''')
    replace(p,'''    if (page == P_VIS) {
        draw_living_sky();
        shown_page = P_VIS;
    } else
        draw_page();''','''    if(page==P_VIS){
        rs_banner_expire();draw_living_sky();shown_page=P_VIS;rs_banner_draw();
    }else rs_draw_with_banner();''')
    # Display drum audition shortcut instead of the obsolete Home: Back label.
    replace(p,'str_cpy(s, "HOME: BACK", sizeof s);','str_cpy(s, "EDIT: PADS", sizeof s);')
    h=root/'host/sim.c'
    replace(h,'    if (str_eq(cmd, "presetshow"))',HOSTTEST+'    if (str_eq(cmd, "presetshow"))')

HOSTTEST=r'''
    if(str_eq(cmd,"stage13bcheck")){
        unsigned off=0,on=0;
        for(int i=0;i<64;i++){
            project_slot=i;if(!project_load_slot())abort();
            unsigned source=rs_orb_source(OP_DRUM);
            if(source)on++;else off++;
            for(unsigned t=0;t<3;t++){
                unsigned d=rs_orb_route(t,2),e=rs_orb_route(t,3);
                if(d<ORB_KICK||d>=ORB_KICK+8)abort();
                if(e!=ORB_OFF&&(e<ORB_KICK||e>=ORB_KICK+8||e==d))abort();
                for(unsigned r=0;r<2;r++){
                    unsigned x=rs_orb_route(t,r);
                    if(x>=ORB_KICK&&x<ORB_KICK+8)abort();
                }
            }
            /* OFF/ORB toggling must retain all 28 destinations. */
            unsigned saved[7][4];
            for(unsigned t=0;t<7;t++)for(unsigned r=0;r<4;r++)saved[t][r]=rs_orb_route(t,r);
            rs_orb_set_source(OP_DRUM,0);rs_orb_set_source(OP_DRUM,2);
            for(unsigned t=0;t<7;t++)for(unsigned r=0;r<4;r++)if(saved[t][r]!=rs_orb_route(t,r))abort();
        }
        if(off!=55||on!=9)abort();
        project_slot=1;if(!project_load_slot())abort();
        page=P_RES;fw_input_t in={0};in.master=800;in.ms=fm1_ms;app_frame(&in);
        if(rs_keyboard_r2||!rs_banner_active)abort();
        in.pressed=FW_BIT(FW_BTN_HOME);app_frame(&in);
        if(page!=P_RES2||!rs_keyboard_r2)abort();
        in.pressed=FW_BIT(FW_BTN_FX);app_frame(&in);
        if(page!=P_LOC_A||!rs_keyboard_r2)abort();
        in.pressed=0;in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
        if(!rs_keyboard_r2||project_active!=2||rs_banner_start!=fm1_ms)abort();
        in.knob[FW_KNOB_PRESET]=0;in.keys=1;in.keys_pressed=1;
        ls_param[LS_CHANCE]=1;
        le_r2_set(LE_R2_VOLUME,700);
        uint8_t before=le_visual_res_hit;
        app_frame(&in);
        uint32_t mask[4]={0};if(!ls_arp_collect(mask)||mask[0]||mask[1]||mask[2]||mask[3])abort();
        host_frames(8);
        if(!le_r2_meter()||le_visual_res_hit!=before)abort();
        in.keys=in.keys_pressed=0;
        fm1_ms=rs_banner_start+1999;in.ms=fm1_ms;app_frame(&in);
        if(!rs_banner_active)abort();
        fm1_ms++;in.ms=fm1_ms;app_frame(&in);
        if(rs_banner_active||shown_page!=page)abort();
        in.pressed=FW_BIT(FW_BTN_HOME);app_frame(&in);
        if(page!=P_RES||rs_keyboard_r2)abort();
        in.pressed=FW_BIT(FW_BTN_SAVE);app_frame(&in);
        if(page!=P_PROJECT||rs_keyboard_r2)abort();
        in.pressed=0;project_slot=0;in.pressed=FW_BIT(FW_BTN_EDIT);app_frame(&in);
        if(project_active!=0||!rs_banner_active||rs_keyboard_r2)abort();
        puts("STAGE13B PASS 64 drum-ready factory presets, last keyboard target, R2 audio, timed recall");
    }
    if(str_eq(cmd,"focusshow"))printf("FOCUS %u %u %d\n",rs_keyboard_r2,rs_banner_active,project_active);
    if(str_eq(cmd,"drumsource"))rs_orb_set_source(OP_DRUM,atoi(a));
    if(str_eq(cmd,"drumhits")){printf("DRUMHITS");for(unsigned k=0;k<8;k++)printf(" %u",le_visual_drum_hit[k]);puts("");}
'''

def main(root):
    work=root/'build/stage13b';work.mkdir(parents=True,exist_ok=True)
    apply(root);build_host(root,work)
    try: out=run(root,['stage13bcheck']).stdout
    except subprocess.CalledProcessError as e:
        print(e.stdout,e.stderr);raise
    print(out);assert 'STAGE13B PASS' in out
    # A quiet pad must be silent on the drum bus until the user enables ORB.
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def hits(src):
        r=run(root,['master 800','frames 10','knob PRESET 2','frames 2',
                    f'drumsource {src}']+tap('PLAY')+['frames 360','drumhits'])
        return [int(x) for x in next(x for x in r.stdout.splitlines() if x.startswith('DRUMHITS')).split()[1:]]
    muted,enabled=hits(0),hits(2)
    assert sum(muted)==0 and sum(enabled)>0,(muted,enabled)
    from PIL import Image
    for name,lines in [
        ('preset-banner',['knob PRESET 2','frames 2']),
        ('preset-banner-expired',['knob PRESET 2','frames 140']),
        ('drum-routing',['knob PRESET 2','frames 140']+tap('SEQ')+tap('SEQ')),
        ('keyboard-focus-r2',tap('HOME')+tap('FX')+['focusshow'])]:
        run(root,lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),factory_drum_ready=64,drums_default_off=55,drums_default_on=9,drum_hits_off=muted,drum_hits_on=enabled,keyboard_focus=True,preset_banner_ms=2000,user_abi_unchanged=True)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n');print(report)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
