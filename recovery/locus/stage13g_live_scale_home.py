#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Display-only modulation telemetry, Home navigation and a keyboard scale guide."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage13a_presets import build_host, run as host_run

def run(root,lines):
    try:return host_run(root,lines)
    except subprocess.CalledProcessError as e:
        print("HOST COMMANDS:",lines,"STDOUT:",e.stdout,"STDERR:",e.stderr,flush=True)
        raise

def patch(s,old,new,count=1):
    assert s.count(old)==count,(old[:100],s.count(old),count)
    return s.replace(old,new)

def apply_app(root):
    a=root/'firmware/apps/locus/app.c'
    s=a.read_text()
    def rep(o,n,c=1):
        nonlocal s
        s=patch(s,o,n,c)
    rep('P_MIXER, P_SEQ_ROUTING, P_COUNT','P_MIXER, P_SEQ_ROUTING, P_SCALE, P_COUNT')
    rep('    [P_SEQ_ROUTING] = {-1,-1,-1,-1,-1,-1,-1},','    [P_SEQ_ROUTING] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_SCALE] = {-1,-1,-1,-1,-1,-1,-1},')
    rep('"Mixer", "Sequencer Routing" };','"Mixer", "Sequencer Routing", "Scale" };')
    rep('static void draw_slots(void)', LIVE+'\nstatic void draw_slots(void)')
    rep('id >= 0 ? prm_get(id) : 0;', 'id >= 0 ? prm_get(id) : 0;')
    rep('const int32_t v = (s==4', 'const int32_t base = (s==4')
    rep('int force = shown_page != page || shown_prm[s] != id;', '''const int32_t v=page==P_RES&&id>=0?rs_display_param(id):base;
        int force = shown_page != page || shown_prm[s] != id;''')
    rep('''        if (!force && shown_val[s] == v)
            continue;
        draw_slot(s, id, v);
        shown_prm[s] = (int8_t)id;
        shown_val[s] = v;
        le_prepare();''','''        const int prepare=force||(page==P_RES?panel_values[s]!=base:shown_val[s]!=base);
        if(page==P_RES)panel_values[s]=(int16_t)base;
        if(force||shown_val[s]!=v){
            draw_slot(s,id,v);
            shown_prm[s]=(int8_t)id;
            shown_val[s]=v;
        }
        if(prepare)le_prepare();''')
    for name,p in [('POS','POS'),('STRUCT','STRUCT'),('BRIGHT','BRIGHT'),('DAMP','DAMP'),('TUNE','TUNE')]:
        # Only the renderer reads effective values: controls and save retain base.
        start=s.index('static void rs_reactive_resonator(')
        end=s.index('static void draw_resonator(',start)
        block=s[start:end]
        block=patch(block,'le_param[LP_RES_'+name+']','rs_display_param(R_'+p+')')
        s=s[:start]+block+s[end:]
    rep('''        int id=panel_param(page,slot);int32_t v=prm_get(id);
        if(force||panel_values[slot]!=v){sky_tile(slot,id,v);panel_values[slot]=(int16_t)v;le_prepare();}''','''        int id=panel_param(page,slot);int32_t v=rs_display_param(id),base=prm_get(id);
        /* Reuse inactive page caches rather than allocate another array. */
        const int prepare=force||(slot<7?shown_val[slot]!=base:panel_values[slot+3]!=base);
        if(slot<7)shown_val[slot]=base;else panel_values[slot+3]=(int16_t)base;
        if(force||panel_values[slot]!=v){sky_tile(slot,id,v);panel_values[slot]=(int16_t)v;}
        if(prepare)le_prepare();''')
    rep('''        int v=le_r2_get(ids[i]);
        if(force||panel_values[i]!=v||(int)i==hot||(int)i==oldhot){
            if(force||panel_values[i]!=v||hot!=oldhot){
                panel_values[i]=(int16_t)v;
                draw_slot(i,prm[i],v);le_prepare();
            }
        }''','''        int v=rs_display_r2(ids[i]),base=le_r2_get(ids[i]);
        const int highlight=(hot!=oldhot&&((int)i==hot||(int)i==oldhot));
        const int prepare=force||shown_val[i]!=base||highlight;
        shown_val[i]=base;
        if(force||panel_values[i]!=v||highlight){
            panel_values[i]=(int16_t)v;
            draw_slot(i,prm[i],v);
        }
        if(prepare)le_prepare();''')
    rep('const int bright=le_r2_get(LE_R2_BRIGHTNESS),pos=le_r2_get(LE_R2_POSITION);','const int bright=rs_display_r2(LE_R2_BRIGHTNESS),pos=rs_display_r2(LE_R2_POSITION);')
    # R2 position remains evident even before a note rings; other R2 geometry
    # remains unchanged when controls are not modulated.
    rep('int nx=x+wave*amp*rs_sin(t*32/12)/(64*64);','int nx=x+wave*amp*rs_sin(t*32/12)/(64*64)+(pos-le_r2_get(LE_R2_POSITION))*rs_sin(t*32/12)/8000;')
    rep('static int rs_is_seq(int p)', SCALE+'\nstatic int rs_is_seq(int p)')
    rep('    if(page==P_MIXER){rs_mixer_page();','    if(page==P_SCALE){rs_scale_page();shown_page=page;return;}\n    if(page==P_MIXER){rs_mixer_page();')
    rep('    }else mask=in->keys;','    }else if(page==P_SCALE)mask=rs_scale_keys()|in->keys;\n    else mask=in->keys;')
    rep('    static const int PAGE_BTN[] = { FW_BTN_HOME, FW_BTN_FX, FW_BTN_SCL, FW_BTN_SEQ, FW_BTN_ARP };\n    static const int PAGE_OF[] = { P_RES, P_LOC_A, P_ROUTE, P_SEQ, P_CHANCE };',
        '    static const int PAGE_BTN[] = { FW_BTN_FX, FW_BTN_SCL, FW_BTN_SEQ, FW_BTN_ARP };\n    static const int PAGE_OF[] = { P_LOC_A, P_SCALE, P_SEQ, P_CHANCE };')
    rep('''    for (i = 0; i < 5; i++)
        if (in->pressed & FW_BIT(PAGE_BTN[i])) {
            if (PAGE_BTN[i] == FW_BTN_HOME){
                /* R1 -> R2 -> Living Sky, preserving the existing R1 controls. */
                if(page==P_RES)page=P_RES2;
                else if(page==P_RES2)page=P_VIS;
                else page=P_RES;
            }else if (PAGE_BTN[i] == FW_BTN_SEQ)''','''    for (i = 0; i < 4; i++)
        if (in->pressed & FW_BIT(PAGE_BTN[i])) {
            if (PAGE_BTN[i] == FW_BTN_SEQ)''')
    rep('    if (in->pressed & FW_BIT(FW_BTN_GLO)) {','''    if (in->pressed & FW_BIT(FW_BTN_GLO)) {''')
    rep('''        if (page == P_GLOBAL)
            page = P_HOME;
        else if (page == P_HOME)''','''        if (page == P_GLOBAL)
            page = P_ROUTE;
        else if (page == P_ROUTE)
            page = P_HOME;
        else if (page == P_HOME)''')
    rep('    if (page != P_GLOBAL && page != P_HOME)\n        page_back = page;',
        '''    if(prior_page!=page || (in->pressed&FW_BIT(FW_BTN_SAVE)))rs_home_gesture=0;
    else rs_home_button(in);
    if (page != P_GLOBAL && page != P_ROUTE && page != P_HOME)
        page_back = page;''')
    rep('    if (prior_page==P_HOME && page == P_HOME && (in->pressed & FW_BIT(FW_BTN_EDIT))) page=home_track?P_DRUM:P_RES;','    if (prior_page==P_HOME && page == P_HOME && (in->pressed & FW_BIT(FW_BTN_EDIT))) page=P_MIXER;')
    rep('cv_text(10,24,&FONT_S,"EDIT: OPEN",RS_PANEL_JADE);','cv_text(10,24,&FONT_S,"EDIT: MIXER",RS_PANEL_JADE);')
    rep('    }else if(page==P_HOME){\n        const int delta=in->knob[FW_KNOB_ALGO];','''    }else if(page==P_SCALE){
        if(!changing_page){
            int root=(int)rs_scale_root+in->knob[FW_KNOB_1];
            int scale=(int)rs_scale_pick+in->knob[FW_KNOB_2];
            rs_scale_root=(uint8_t)((root%12+12)%12);
            rs_scale_pick=(uint8_t)((scale%6+6)%6);
        }
    }else if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];''')
    rep('fw_led_button(FW_BTN_HOME, page == P_RES || page == P_RES2 || page == P_VIS);','fw_led_button(FW_BTN_HOME, rs_home_page(page));')
    rep('fw_led_button(FW_BTN_SCL, page == P_ROUTE);','fw_led_button(FW_BTN_SCL, page == P_SCALE);')
    rep('fw_led_button(FW_BTN_GLO, page == P_GLOBAL || page == P_HOME);','fw_led_button(FW_BTN_GLO, page == P_GLOBAL || page == P_ROUTE || page == P_HOME);')
    a.write_text(s)

LIVE=r'''
/* Read-only audio telemetry; zero means unmodulated, otherwise value+25.
 * Never use this in an encoder, preset capture, or DSP path. */
static int rs_display_param(int id){
    int idx=-1;
    if(id>=R_TUNE&&id<=R_POS)idx=id-R_TUNE;
    else switch(id){
        case L_POS:idx=5;break;case L_SIZE:idx=6;break;case L_PITCH:idx=7;break;
        case L_DENS:idx=8;break;case L_TEX:idx=9;break;case L_BLEND:idx=10;break;
        case L_SPREAD:idx=11;break;case L_FB:idx=12;break;
    }
    int v=idx>=0?le_visual_effective[idx]:0;
    return v?v-25:prm_get(id);
}
static int rs_display_r2(int id){
    int idx=id==LE_R2_TUNE?13:id>=LE_R2_STRUCTURE&&id<=LE_R2_POSITION?13+id:-1;
    int v=idx>=0?le_visual_effective[idx]:0;
    return v?v-25:le_r2_get(id);
}
'''
SCALE=r'''
/* UI-only scale guide. Use the existing scale weights; the seven-note
 * Pelog collection is microtonal, projected to the nearest keyboard key.
 * No changes to Orbiter quantization, pitch, keyboard or preset records. */
static uint8_t rs_scale_root,rs_scale_pick,rs_home_gesture;
static uint32_t rs_home_press_ms;
static const char* const rs_scale_notes[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static unsigned rs_scale_mask(unsigned root,unsigned scale){
    unsigned source=rs_orb_scale_mask(scale,scale==3?0:4),mask=0;
    for(unsigned i=0;i<rs_orb_scale_count[scale];i++)if(source&(1u<<i))
        mask|=1u<<((root+(rs_orb_scale_cents[scale][i]+50u)/100u)%12u);
    return mask;
}
static uint32_t rs_scale_keys(void){
    unsigned pitch=rs_scale_mask(rs_scale_root,rs_scale_pick);
    uint32_t keys=0;
    for(unsigned k=0;k<FW_KEYS;k++)if(pitch&(1u<<((FW_KEY_BASE_NOTE+k)%12u)))keys|=FW_BIT(k);
    return keys;
}
static void rs_scale_page(void){
    if(shown_page==page&&panel_values[0]==rs_scale_root&&panel_values[1]==rs_scale_pick)return;
    panel_values[0]=rs_scale_root;panel_values[1]=rs_scale_pick;
    const unsigned mask=rs_scale_mask(rs_scale_root,rs_scale_pick);
    cv_begin(240,24,C_BG);cv_text(8,4,&FONT_S,"Scale",C_WHITE);
    cv_text(235-text_w(&FONT_O,"KEY GUIDE"),6,&FONT_O,"KEY GUIDE",RS_PANEL_LILAC);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    cv_begin(240,82,C_BG);
    rs_knob_number(6,5,1,RS_PANEL_JADE);cv_text(20,4,&FONT_S,"KEY",C_GRAY);
    rs_knob_number(86,5,2,RS_PANEL_LILAC);cv_text(102,4,&FONT_S,"SCALE",C_GRAY);
    rs_fit(2,29,76,rs_scale_notes[rs_scale_root],RS_PANEL_CHAMP);
    rs_fit(78,29,160,rs_orb_scale_name(rs_scale_pick),RS_PANEL_JADE);
    cv_rect(0,81,240,1,C_LINE);cv_blit(0,24);le_prepare();
    cv_begin(240,86,C_BG);
    static const uint8_t white[]={0,2,4,5,7,9,11},black[]={1,3,6,8,10},bx[]={0,1,3,4,5};
    for(unsigned i=0;i<7;i++){
        unsigned n=white[i],x=8+32*i;
        uint16_t c=n==rs_scale_root?RS_PANEL_CHAMP:(mask&(1u<<n))?RS_PANEL_JADE:RS_PANEL_EDGE;
        cv_rect(x,2,30,65,c);
        cv_text(x+(30-text_w(&FONT_O,rs_scale_notes[n]))/2,50,&FONT_O,rs_scale_notes[n],C_BG);
    }
    for(unsigned i=0;i<5;i++){
        unsigned n=black[i],x=30+32*bx[i];
        uint16_t c=n==rs_scale_root?RS_PANEL_CHAMP:(mask&(1u<<n))?RS_PANEL_JADE:C_BG;
        cv_rect(x-2,0,22,42,C_BG);cv_rect(x,1,18,38,c);
    }
    cv_blit(0,106);le_prepare();
    cv_begin(240,48,C_BG);
    rs_fit(0,3,240,rs_scale_pick>=3?"NEAREST SEMITONES":"HIGHLIGHTED KEYS",C_GRAY);
    rs_fit(0,25,240,"GUIDE ONLY - PLAY ANY NOTE",C_GRAY);cv_blit(0,192);le_prepare();
}
static int rs_home_page(int p){return p==P_RES||p==P_RES2||p==P_DRUM||p==P_VIS;}
static void rs_home_step(int dir){
    static const uint8_t order[]={P_RES,P_RES2,P_DRUM,P_VIS};
    for(unsigned i=0;i<4;i++)if(page==order[i]){page=order[(i+dir+4)&3u];return;}
    page=P_RES;
}
static void rs_home_button(const fw_input_t* in){
    const uint32_t bit=FW_BIT(FW_BTN_HOME);
    if(in->pressed&bit){rs_home_press_ms=in->ms;rs_home_gesture=1;}
    if(rs_home_gesture==1&&(in->ms-rs_home_press_ms)>=450u&&((in->held|in->released)&bit)){
        rs_home_step(-1);rs_home_gesture=2;
    }
    if(in->released&bit){
        if(rs_home_gesture==1)rs_home_step(1);
        rs_home_gesture=0;
    }
}
'''

def apply(root):
    # Modulation can legitimately reach exactly 1.0. The upstream interpolator
    # always reads the next sample, so the final table entry must be returned
    # directly instead of interpolated past the 257-entry grain-size LUT.
    grain=root/'third_party/eurorack/clouds/dsp/granular_sample_player.h'
    grain.write_text(patch(grain.read_text(),
        'float grain_size = Interpolate(lut_grain_size, parameters.size, 256.0f);',
        'float grain_size = parameters.size >= 1.0f ? lut_grain_size[256] : Interpolate(lut_grain_size, parameters.size, 256.0f);'))
    apply_app(root)
    h=root/'firmware/apps/locus/locus.h';s=h.read_text()
    h.write_text(patch(s,'extern volatile int16_t le_visual_cv[5];','extern volatile int16_t le_visual_cv[5];\nextern volatile int16_t le_visual_effective[18];'))
    e=root/'firmware/apps/locus/locus_engine.cc';s=e.read_text()
    # Definition belongs outside anonymous namespace, next to existing extern-C globals.
    import re
    match=re.search(r'(?m)^([^\n]*\bvolatile int16_t le_visual_cv\[5\][^\n]*;)',s)
    assert match,'live CV definition missing'
    s=s[:match.end()]+'\nvolatile int16_t le_visual_effective[18];'+s[match.end():]
    old='''  int32_t sum=rs_mod_sum[destination];
  if(!sum)return sm[lp];
  return (float)rs_cv_effective(destination,(int32_t)sm[lp],sum);'''
    new='''  int32_t sum=rs_mod_sum[destination];
  if(!sum){le_visual_effective[destination]=0;return sm[lp];}
  const int32_t applied=rs_cv_effective(destination,(int32_t)sm[lp],sum);
  le_visual_effective[destination]=(int16_t)(applied+25);
  return (float)applied;'''
    s=patch(s,old,new)
    s=patch(s,'  t->note=r2_control.note;', '''  for(unsigned i=0;i<5;i++){
    const unsigned id=i?i:LE_R2_TUNE;
    le_visual_effective[13+i]=t->v[id]!=r2_control.v[id]?(int16_t)(t->v[id]+25):0;
  }
  t->note=r2_control.note;''')
    e.write_text(s)
    h=root/'host/sim.c';s=h.read_text()
    h.write_text(patch(s,'    if(str_eq(cmd,"stage13fcheck")){',TEST+'\n    if(str_eq(cmd,"stage13fcheck")){'))
TEST=r'''
    if(str_eq(cmd,"stage13gcheck")){
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        const uint32_t home=FW_BIT(FW_BTN_HOME),glo=FW_BIT(FW_BTN_GLO),scl=FW_BIT(FW_BTN_SCL);
        const int order[]={P_RES,P_RES2,P_DRUM,P_VIS};
        page=P_RES;shown_page=-1;
        for(int j=0;j<4;j++){
            in.pressed=in.held=home;in.ms+=100;app_frame(&in);if(page!=order[j])abort();
            in.pressed=in.held=0;in.released=home;in.ms+=80;app_frame(&in);
            if(page!=order[(j+1)&3])abort();in.released=0;
        }
        for(int j=0;j<4;j++){
            in.pressed=in.held=home;in.ms+=100;app_frame(&in);
            in.pressed=0;in.ms+=449;app_frame(&in);if(page!=order[(4-j)&3])abort();
            in.ms++;app_frame(&in);if(page!=order[(3-j)&3])abort();
            in.ms+=800;app_frame(&in);if(page!=order[(3-j)&3])abort();
            in.held=0;in.released=home;app_frame(&in);if(page!=order[(3-j)&3])abort();
            in.released=0;
        }
        in.pressed=glo;app_frame(&in);if(page!=P_GLOBAL)abort();
        app_frame(&in);if(page!=P_ROUTE)abort();app_frame(&in);if(page!=P_HOME)abort();
        app_frame(&in);if(page!=P_RES)abort();
        in.pressed=scl;app_frame(&in);if(page!=P_SCALE)abort();
        unsigned oldscale=rs_orb_scale();int oldtranspose=prm_get(S_TRANSPOSE);
        in.pressed=0;in.knob[FW_KNOB_1]=2;in.knob[FW_KNOB_2]=1;app_frame(&in);
        if(rs_scale_root!=2||rs_scale_pick!=1||rs_orb_scale()!=oldscale||prm_get(S_TRANSPOSE)!=oldtranspose)abort();
        if(rs_scale_mask(0,0)!=0xab5||rs_scale_mask(0,1)!=0x5ad||rs_scale_mask(0,2)!=0x2a5)abort();
        if(rs_scale_mask(2,0)!=((0xab5u<<2|0xab5u>>10)&4095u))abort();
        for(unsigned k=0;k<FW_KEYS;k++)if(!!(rs_scale_keys()&FW_BIT(k))!=!!(rs_scale_mask(2,1)&(1u<<((FW_KEY_BASE_NOTE+k)%12u))))abort();
        in.knob[FW_KNOB_1]=in.knob[FW_KNOB_2]=0;
        /* The UI must never write the base knob from a modulated readout. */
        prm_set(R_POS,500);le_visual_effective[4]=725;page=P_RES;shown_page=-1;draw_page();
        if(rs_display_param(R_POS)!=700||shown_val[6]!=700||prm_get(R_POS)!=500)abort();
        le_visual_effective[4]=0;draw_page();if(shown_val[6]!=500)abort();
        prm_set(L_SIZE,500);le_visual_effective[6]=225;page=P_LOC_A;shown_page=-1;draw_page();
        if(panel_values[1]!=200||prm_get(L_SIZE)!=500)abort();
        le_visual_effective[6]=0;draw_page();if(panel_values[1]!=500)abort();
        le_r2_set(LE_R2_POSITION,500);le_visual_effective[17]=825;page=P_RES2;shown_page=-1;draw_page();
        if(panel_values[6]!=800||le_r2_get(LE_R2_POSITION)!=500)abort();
        le_visual_effective[17]=0;draw_page();if(panel_values[6]!=500)abort();
        puts("STAGE13G PASS Home tap/hold, GLO routing, scale guide, live values and base isolation");
    }
    if(str_eq(cmd,"stage13gmodsetup")){
        mod_defaults(&mod_ui);mod_ui.count=2;
        mod_ui.route[0]=(le_mod_route_t){4,4,75};mod_ui.route[1]=(le_mod_route_t){4,6,75};
        mod_ui.lfo[0].increment=4295000u;mod_ui.lfo[0].depth=32767;mod_ui.lfo[0].waveform=1;
        prm_set(R_POS,500);prm_set(L_SIZE,500);le_sky_enabled=1;
        mod_dirty=1;mod_flush();
        for(unsigned i=0;i<7;i++)for(unsigned row=0;row<4;row++)rs_orb_set_route(i,row,1);
        ls_param[LS_PLAY]=0;
    }
    if(str_eq(cmd,"stage13gorbsetup")){
        mod_defaults(&mod_ui);mod_ui.count=0;mod_dirty=1;mod_flush();
        for(unsigned i=0;i<7;i++)for(unsigned row=0;row<4;row++)rs_orb_set_route(i,row,1);
        rs_orb_set_route(6,0,7);rs_orb_set_route(6,1,9);rs_orb_set_route(6,2,21);
        prm_set(R_POS,500);prm_set(L_SIZE,500);le_r2_set(LE_R2_POSITION,500);le_sky_enabled=1;
        prm_set(O_RATE,1000);ls_param[LS_BPM]=240;ls_param[LS_PLAY]=1;
    }
    if(str_eq(cmd,"stage13gmodget"))
        printf("LIVE %d %d %d %d %d %d\n",rs_display_param(R_POS),rs_display_param(L_SIZE),prm_get(R_POS),prm_get(L_SIZE),rs_display_r2(LE_R2_POSITION),le_r2_get(LE_R2_POSITION));
'''
def main(root):
    work=root/'build/stage13g';work.mkdir(parents=True,exist_ok=True)
    previous=json.loads((root/'build/stage13f/verification.json').read_text())
    assert previous['app_sha256']=='03865db6df33880423cab58f4b2b4c2512815cd4987e47731bb5ea54db989b70'
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def pcm(name,lines):
        p=work/(name+'.wav');run(root,lines+[f'wav {p}'])
        with wave.open(str(p),'rb') as w:return w.readframes(w.getnframes())
    seq=['master 800','frames 10','knob PRESET 3','frames 3']+tap('PLAY')+['frames 240']
    before=pcm('before',seq)
    apply(root);build_host(root,work)
    after=pcm('after',seq)
    import array
    b=array.array('h',before);a=array.array('h',after)
    delta=[abs(x-y) for x,y in zip(b,a)]
    audio=dict(exact=before==after,frames_before=len(b)//2,frames_after=len(a)//2,
               mismatch=sum(v!=0 for v in delta),max_delta=max(delta,default=0),
               first_mismatch=next((i for i,v in enumerate(delta) if v),None))
    (work/'audio.json').write_text(json.dumps(audio,indent=2)+'\n');print(audio,flush=True)
    for cmd in ('stage13gcheck','stage13fcheck','stage13echeck'):
        try: result=run(root,[cmd]).stdout
        except subprocess.CalledProcessError as e:print(e.stdout,e.stderr);raise
        print(result);assert 'PASS' in result
    result=run(root,['stage13gmodsetup']+['frames 8','stage13gmodget']*16).stdout
    print(result)
    vals=[list(map(int,l.split()[1:])) for l in result.splitlines() if l.startswith('LIVE ')]
    assert len(vals)==16 and len({v[0] for v in vals})>1 and len({v[1] for v in vals})>1
    assert all(v[2:4]==[500,500] for v in vals)
    assert any(v[1]==1000 for v in vals) and any(v[1]==0 for v in vals),vals
    result=run(root,['stage13gorbsetup']+['frames 24','stage13gmodget']*20).stdout
    print(result)
    vals=[list(map(int,l.split()[1:])) for l in result.splitlines() if l.startswith('LIVE ')]
    assert len(vals)==20 and all(len({v[i] for v in vals})>1 for i in (0,1,4)),vals
    assert all(v[2:4]==[500,500] and v[5]==500 for v in vals)
    from PIL import Image
    base=['frames 5']
    screens=[('drums',base+tap('HOME')+tap('HOME')),('scale',base+tap('SCL')+['knob K1 2','knob K2 1','frames 4']),
             ('settings-routing',base+tap('GLO')+tap('GLO')),('live-resonator',base+['stage13gmodsetup','frames 24']),
             ('live-sky',base+['stage13gmodsetup','frames 24']+tap('FX'))]
    for name,lines in screens:
        run(root,lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=previous['pool_free'],(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    assert audio['exact'],'audio changed; inspect audio.json'
    report=dict(home_hold_ms=450,home_cycle=['R1','R2','Drums','Living Sky'],routing_in_glo=True,scale_guide=True,
        live_modulation=True,base_values_unchanged=True,audio_exact=True,user_abi_unchanged=True,
        ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest())
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
