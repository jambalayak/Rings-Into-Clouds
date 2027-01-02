# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13W: settings cleanup and flash-only integrated instrument handbooks."""
import stage13v_save_overwrite as previous

GUIDES=r'''
/* Original control maps for the RESONANT SKY implementation, not copies of
 * manufacturers' panel artwork. All guide strings and maps live in XIP.
 * Render 240x96 or smaller strips using the existing shared canvas. */
typedef struct {const char* title;const char* a;const char* b;const char* c;} rs_help_t;
static const rs_help_t rs_help_res[]={
 {"ALGO - Model (R1)","Modal: resonant bars and plates.","Sympathy: coupled ringing strings.","String: dispersive, inharmonic tones."},
 {"R1 model continued","FM Voice: FM synthesis voice.","Chords: tuned sympathetic strings.","Select a model with ALGO."},
 {"SELECT - Voices","Choose 1, 2 or 4 ringing voices.","New notes can share natural tails.","More voices may use more DSP."},
 {"OCT +/- - Frequency","Tap to shift one semitone.","Hold to shift by an octave.","Keyboard pitch follows this offset."},
 {"K1 - Structure","Changes the physical model.","Move from simple harmonics toward","different material and string shapes."},
 {"K2 - Brightness","Controls upper harmonic energy.","Low is dark and soft; high adds","brighter resonant partials."},
 {"K3 - Damping","Changes how resonance decays.","Explore short percussive strikes","or long, sustained ringing."},
 {"K4 - Position","Moves the virtual strike point.","Different positions emphasise","different harmonic modes."},
 {"Exciter","Strike: internally triggered notes.","Input: excite with routed USB audio.","Onsets: trigger from input attacks."},
 {"Resonator 2","Same K1-K4 and pitch controls.","Its string engine has two FX states.","Mixer provides its separate level."},
 {"PLAY and routing","Sequencer or Orbiter can strike","and pitch either resonator.","EDIT opens the mixer."},
};
static const rs_help_t rs_help_sky[]={
 {"ALGO - Mode","Granular: overlapping grains.","Stretch: alter time and pitch.","Looper: repeat captured material."},
 {"Spectral mode","Processes the input spectrum.","Useful for smeared and sustained","harmonic textures."},
 {"SELECT - Sky input","Controls Resonator-to-Sky level.","USB-to-Sky level is in Preferences.","Use mixer for Sky output level."},
 {"FX - Grains bank","K1 Position; K2 Size.","K3 Density; K4 Texture.","Press FX again for Blend bank."},
 {"K1 - Position","Selects a point in recorded audio.","Modulate it to explore different","parts of the capture buffer."},
 {"K2 - Size","Adjusts the grain duration.","Short grains scatter sound; long","grains expose more of the source."},
 {"K3 - Density","Changes grain spacing and rate.","The centre gives sparse grains.","Move either way for more activity."},
 {"K4 - Texture","Changes the grain envelope and","diffusion character, from sharp","fragments to smoothed textures."},
 {"FX - Blend bank","K1 Pitch; K2 Blend.","K3 Stereo spread; K4 Feedback.","Functions vary with Sky mode."},
 {"K1 - Pitch","Transposes the captured sound.","Centre keeps the original pitch.","Try octaves for layered textures."},
 {"K2 - Blend","Balances dry and processed audio.","Use the mixer to set output level.","Higher blend favours the effect."},
 {"K3 - Stereo spread","Widens the processed sound.","Higher values distribute grains","across the stereo field."},
 {"K4 - Feedback","Returns processed audio to Sky.","Increase for evolving echoes;","reduce if tails build up too much."},
 {"OCT+ - Freeze","Stops recording new input.","Play from the captured audio.","Press OCT+ again to resume."},
 {"Quality","GLO: choose high or low quality,","stereo or mono. The buffer and","processing character can change."},
};
static const rs_help_t rs_help_orb[]={
 {"ALGO - BPM","Sets the main sequencer tempo.","OCT +/- changes transpose.","PLAY runs the generator."},
 {"T bank - K1 Rate","Clock subdivision from quarter","notes to sixty-fourth notes.","Triplets are also available."},
 {"T bank - K2 Bias","Changes the balance of random","trigger events between outputs.","Explore asymmetric rhythms."},
 {"T bank - K3 Jitter","Changes timing randomness.","Low is tight; high is irregular.","Use with rate for rhythmic variation."},
 {"T bank - K4 Deja Vu","Controls reuse of random events.","Centre locks the remembered loop.","Move away to introduce variation."},
 {"X bank - K1 Spread","Expands or narrows the range","of generated pitch/CV values.","Lower values cluster the output."},
 {"X bank - K2 Bias","Moves the random value centre.","Use it to shift pitch tendencies","or modulation emphasis."},
 {"X bank - K3 Steps","Shapes smooth versus stepped CV.","In quantised mode it selects","notes from the chosen scale."},
 {"X bank - K4 Length","Sets the Deja Vu memory length.","Short loops repeat quickly.","Long loops give longer phrases."},
 {"Steps bank","K1 Steps; K2 Scale.","K3 Trigger Mode selects how","the t outputs are generated."},
 {"Deja Vu bank","Set repeat behaviour for t and X.","Other controls request changes","to their remembered sequences."},
 {"Gate bank","K1 Width; K2 Random width.","K3 CV range; K4 reset.","Adjust gate shape and CV span."},
 {"T1 / T2 / T3","T1 and T3 send random gates.","T2 provides the clock.","Routes can trigger sound or drums."},
 {"X1 / X2 / X3","Three pitch or modulation values.","They follow their t clock lanes.","Route each independently."},
 {"Y output","Slow random modulation source.","Route to a parameter instead of","a note or trigger."},
 {"SEQ - Orbiter routing","T and X/Y each have four rows.","Choose OFF or a destination.","SEQ also opens source routing."},
 {"SELECT - Banks","Switch T, X, Steps, Deja Vu","and Gate settings. Highlighted","knob numbers show active controls."},
};
static uint8_t rs_help_scroll;
static int rs_help_page(int p){return p>=P_GUIDE_RES&&p<=P_GUIDE_ORB;}
static int rs_settings_page(int p){return p==P_GLOBAL||p==P_ROUTE||p==P_SYSTEM||rs_help_page(p);}
static const rs_help_t* rs_help_entries(int p,unsigned* n){
    if(p==P_GUIDE_RES){*n=sizeof rs_help_res/sizeof *rs_help_res;return rs_help_res;}
    if(p==P_GUIDE_SKY){*n=sizeof rs_help_sky/sizeof *rs_help_sky;return rs_help_sky;}
    *n=sizeof rs_help_orb/sizeof *rs_help_orb;return rs_help_orb;
}
static void rs_help_input(const fw_input_t* in){
    unsigned n;rs_help_entries(page,&n);
    int delta=in->knob[FW_KNOB_SELECT]+3*in->knob[FW_KNOB_ALGO];
    if(delta){
        unsigned next=(unsigned)project_clamp((int)rs_help_scroll+delta,0,n);
        if(next!=rs_help_scroll){rs_help_scroll=(uint8_t)next;shown_page=-1;}
    }
}
/* Native, labelled miniature of the actual software control grouping. */
static void rs_help_knob(unsigned x,unsigned y,const char* label,uint16_t ink){
    rs_dial(x,y+22,15,500,0,1000,ink,1);
    rs_fit(x-29,y+43,58,label,ink);
}
static void rs_help_cover(void){
    static const char* const res[]={"FREQ","VOICES","MODEL","EXCITER","STRUCT","BRIGHT","DAMP","POS"};
    static const char* const sky[]={"POS","SIZE","PITCH","DENSITY","TEXTURE","BLEND","SPREAD","FDBK"};
    static const char* const orb[]={"RATE","DEJA VU","SPREAD","MEMORY","T BIAS","JITTER","STEPS","X BIAS"};
    const char* const* labels=page==P_GUIDE_RES?res:page==P_GUIDE_SKY?sky:orb;
    for(unsigned row=0;row<2;row++){
        cv_begin(240,96,C_BG);
        cv_rect(3,0,234,96,C_BAND);cv_rect(5,2,230,92,C_BG);
        rs_fit(0,5,240,row?(page==P_GUIDE_RES?"RESONANCE":page==P_GUIDE_SKY?"BLEND / TEXTURE":"TRIGGER / CV"):(page==P_GUIDE_RES?"RINGS":page==P_GUIDE_SKY?"CLOUDS":"MARBLES"),RS_PANEL_CHAMP);
        for(unsigned i=0;i<4;i++)rs_help_knob(29+i*60,22,labels[row*4+i],i<2?RS_PANEL_JADE:RS_PANEL_LILAC);
        cv_blit(0,24+96*row);le_prepare();
    }
}
static void rs_help_draw(void){
    if(shown_page==page)return;
    unsigned n;const rs_help_t* e=rs_help_entries(page,&n);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,PAGE_TITLE[page],C_WHITE);
    char b[8];fmt_int(b,rs_help_scroll);cv_text(234-text_w(&FONT_O,b),5,&FONT_O,b,RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    if(!rs_help_scroll)rs_help_cover();
    else for(unsigned row=0;row<3;row++){
        unsigned i=rs_help_scroll-1u+row;
        cv_begin(240,64,C_BG);
        if(i<n){
            cv_text(6,2,&FONT_S,e[i].title,RS_PANEL_JADE);
            cv_text(6,19,&FONT_O,e[i].a,C_WHITE);
            cv_text(6,33,&FONT_O,e[i].b,C_WHITE);
            cv_text(6,47,&FONT_O,e[i].c,C_WHITE);
        }
        cv_rect(0,63,240,1,C_LINE);cv_blit(0,24+row*64);le_prepare();
    }
    cv_begin(240,24,C_BG);cv_rect(0,0,240,1,C_LINE);
    cv_text(5,5,&FONT_O,"SEL: SCROLL",C_GRAY);
    cv_text(92,5,&FONT_O,"ALGO: JUMP",C_GRAY);
    cv_text(187,5,&FONT_O,"GLO >",C_WHITE);
    cv_blit(0,216);le_prepare();
}
static void rs_system_draw(void){
    if(shown_page==page&&frame_n%15u)return;
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"System",C_WHITE);cv_text(150,4,&FONT_S,"Stage 13W",RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    cv_begin(240,96,C_BG);
    diag_value(6,6,"CPU % ",fw_stats.cpu_q8*100u>>8);
    diag_value(6,29,"Peak block us ",fw_stats.audio_max_us);
    diag_value(6,52,"Late blocks ",fw_stats.audio_late);
    diag_value(6,75,"Block budget us ",FW_BLOCK*1000000u/FW_FS);
    cv_blit(0,24);le_prepare();
    cv_begin(240,96,C_BG);
#ifndef FW_HOST
    extern uint32_t _bss_end[],_pool_start[],_pool_end[];
    diag_value(6,8,"RAM spare B ",0x01c20000u-(uintptr_t)_bss_end);
    diag_value(6,33,"DSP spare B ",0x54000u-((uintptr_t)_pool_end-(uintptr_t)_pool_start));
#else
    cv_text(6,8,&FONT_O,"RAM / DSP: native build only",C_GRAY);
#endif
    cv_text(6,63,&FONT_O,"Static reserves, not live usage.",C_GRAY);
    cv_blit(0,120);le_prepare();
    cv_begin(240,24,C_BG);cv_text(5,5,&FONT_O,"GLO: NEXT   HOME: EXIT",C_GRAY);cv_blit(0,216);le_prepare();
}
'''
def patch(source):
    s=previous.patch(source)
    def rep(a,b):
        nonlocal s
        assert s.count(a)==1, a
        s=s.replace(a,b)
    rep('P_MIXER, P_SEQ_ROUTING, P_SCALE, P_COUNT','P_MIXER, P_SEQ_ROUTING, P_SCALE, P_SYSTEM, P_GUIDE_RES, P_GUIDE_SKY, P_GUIDE_ORB, P_COUNT')
    rep('[P_ROUTE] = { O_RES_OUT, O_USB_OUT, O_EXCITE, O_USB_RES, O_USB_LOC, O_RES_LOC, O_LOC_OUT }','[P_ROUTE] = { -1, -1, -1, O_USB_RES, O_USB_LOC, O_USB_OUT, O_EXCITE }')
    rep('[P_VIS] = { -1, -1, -1, -1, -1, -1, -1 },','[P_VIS] = { -1, -1, -1, -1, -1, -1, -1 },\n    [P_SYSTEM] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_GUIDE_RES] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_GUIDE_SKY] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_GUIDE_ORB] = {-1,-1,-1,-1,-1,-1,-1},')
    rep('"Sky Blend", "Routing", "Melody"','"Sky Blend", "Preferences", "Melody"')
    rep('"Mixer", "Sequencer Routing", "Scale" };','"Mixer", "Sequencer Routing", "Scale", "System", "Resonator Guide", "Sky Guide", "Orbiter Guide" };')
    # Remove redundant old diagnostics and legacy routing drawing while keeping
    # the unique USB controls and exciter accessible in Preferences.
    start=s.index('static void draw_global(void)')
    end=s.index('static void draw_project(void)',start)
    s=s[:start]+'''static void draw_global(void){
    cv_begin(240,VIS_H,C_BG);
    cv_text(6,5,&FONT_O,"MIDI and clock source",C_GRAY);
    cv_text(6,24,&FONT_O,"Grains: trigger from keys",C_GRAY);
    cv_text(6,43,&FONT_O,"Quality: Sky audio format",C_GRAY);
    cv_text(6,67,&FONT_O,"GLO: NEXT",C_WHITE);
    cv_blit(0,VIS_Y);
}

'''+s[end:]
    start=s.index('static void draw_route(void)')
    end=s.index('/* the steps:',start)
    s=s[:start]+'''static void draw_route(void){
    cv_begin(240,VIS_H,C_BG);
    cv_text(6,5,&FONT_O,"USB input and direct output levels",C_GRAY);
    cv_text(6,25,&FONT_O,"Exciter: Resonator 1 input source",C_GRAY);
    cv_text(6,45,&FONT_O,"Instrument levels: EDIT mixer",C_GRAY);
    cv_text(6,67,&FONT_O,"GLO: NEXT",C_WHITE);
    cv_blit(0,VIS_Y);
}

'''+s[end:]
    rep('static void draw_page(void)\n{',GUIDES+'\nstatic void draw_page(void)\n{')
    rep('    if(page==P_SCALE){rs_scale_page();shown_page=page;return;}','    if(rs_help_page(page)){rs_help_draw();shown_page=page;return;}\n    if(page==P_SYSTEM){rs_system_draw();shown_page=page;return;}\n    if(page==P_SCALE){rs_scale_page();shown_page=page;return;}')
    rep('''        if (page == P_GLOBAL)
            page = P_ROUTE;
        else if (page == P_ROUTE)
            page = P_HOME;
        else if (page == P_HOME)
            page = page_back;
        else {
            page_back = page;
            page = P_GLOBAL;
        }''','''        if(page==P_GLOBAL)page=P_ROUTE;
        else if(page==P_ROUTE)page=P_SYSTEM;
        else if(page==P_SYSTEM)page=P_GUIDE_RES;
        else if(page==P_GUIDE_RES)page=P_GUIDE_SKY;
        else if(page==P_GUIDE_SKY)page=P_GUIDE_ORB;
        else if(page==P_GUIDE_ORB)page=page_back;
        else {page_back=page;page=P_GLOBAL;}
        if(rs_help_page(page))rs_help_scroll=0;''')
    rep('if (page != P_GLOBAL && page != P_ROUTE && page != P_HOME)','if (!rs_settings_page(page) && page != P_HOME)')
    rep('if (!panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_REC)))','if (!rs_help_page(page)&&page!=P_SYSTEM&&!panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_REC)))')
    rep('if (in->pressed & FW_BIT(FW_BTN_OCT_DOWN)) {','if (!rs_help_page(page)&&page!=P_SYSTEM&&(in->pressed & FW_BIT(FW_BTN_OCT_DOWN))) {')
    rep('if (page!=P_PROJECT&&!panel_is_sky(page)&&(in->pressed & FW_BIT(FW_BTN_OCT_UP)))','if (page!=P_PROJECT&&!rs_help_page(page)&&page!=P_SYSTEM&&!panel_is_sky(page)&&(in->pressed & FW_BIT(FW_BTN_OCT_UP)))')
    rep('''    }else if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];''','''    }else if(rs_help_page(page)){
        if(!changing_page)rs_help_input(in);
    }else if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];''')
    rep('fw_led_button(FW_BTN_GLO, page == P_GLOBAL || page == P_ROUTE || page == P_HOME);','fw_led_button(FW_BTN_GLO, rs_settings_page(page));')
    return s

COMMAND='stage13wcheck'
PASS_TAG='STAGE13W PASS'
HOST=previous.HOST.replace('"stage13vcheck"','"stage13wcheck"')+r'''
    if(str_eq(cmd,"stage13wcheck")){
        #define WCHECK(c) do {if(!(c)){fprintf(stderr,"guide check line %d page=%d scroll=%u\n",__LINE__,page,rs_help_scroll);abort();}}while(0)
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        #define WTAP(b) do {in.pressed=in.held=FW_BIT(b);app_frame(&in);in.pressed=in.held=0;in.released=FW_BIT(b);app_frame(&in);in.released=0;}while(0)
        project_slot=rs_category_slot(0);WCHECK(project_load_slot());page=P_RES;
        int origin=project_active,oct=key_oct,freeze=le_param[LP_LOC_FREEZE];
        uint32_t epoch=project_epoch;
        const int p[]={P_GLOBAL,P_ROUTE,P_SYSTEM,P_GUIDE_RES,P_GUIDE_SKY,P_GUIDE_ORB,P_RES};
        for(unsigned i=0;i<7;i++){
            WTAP(FW_BTN_GLO);WCHECK(page==p[i]&&project_active==origin&&project_epoch==epoch);
            if(rs_help_page(page)){
                unsigned n;const rs_help_t* a=rs_help_entries(page,&n);
                WCHECK(n>=10&&rs_help_scroll==0);
                for(unsigned j=0;j<n;j++){
                    WCHECK(text_w(&FONT_S,a[j].title)<=228);
                    WCHECK(text_w(&FONT_O,a[j].a)<=228&&text_w(&FONT_O,a[j].b)<=228&&text_w(&FONT_O,a[j].c)<=228);
                    in.knob[FW_KNOB_SELECT]=1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
                    WCHECK(rs_help_scroll==j+1);
                }
                in.knob[FW_KNOB_ALGO]=100;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;WCHECK(rs_help_scroll==n);
                WTAP(FW_BTN_OCT_DOWN);WTAP(FW_BTN_OCT_UP);WTAP(FW_BTN_REC);
                WCHECK(key_oct==oct&&le_param[LP_LOC_FREEZE]==freeze&&project_epoch==epoch);
                in.knob[FW_KNOB_ALGO]=-100;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;WCHECK(rs_help_scroll==0);
            }
        }
        WCHECK(PAGE_PRM[P_ROUTE][3]==O_USB_RES&&PAGE_PRM[P_ROUTE][4]==O_USB_LOC&&PAGE_PRM[P_ROUTE][5]==O_USB_OUT&&PAGE_PRM[P_ROUTE][6]==O_EXCITE);
        WTAP(FW_BTN_GLO);WTAP(FW_BTN_GLO);WTAP(FW_BTN_GLO);WTAP(FW_BTN_GLO);
        WCHECK(page==P_GUIDE_RES);
        WTAP(FW_BTN_HOME);WCHECK(page==P_RES);
        WTAP(FW_BTN_GLO);WTAP(FW_BTN_GLO);WTAP(FW_BTN_GLO);WTAP(FW_BTN_GLO);
        in.knob[FW_KNOB_PRESET]=1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        WCHECK(page==P_GUIDE_RES&&project_active==rs_category_slot(1)&&project_epoch==epoch);
        puts("STAGE13W PASS six settings pages, all 43 guide entries and text bounds, scroll, HOME, global recall and read-only controls");
        #undef WTAP
        #undef WCHECK
    }
'''
