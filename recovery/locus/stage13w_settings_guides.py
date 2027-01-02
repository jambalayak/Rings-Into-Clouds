# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13W: settings cleanup and flash-only integrated instrument handbooks."""
import stage13v_save_overwrite as previous

GUIDES=r'''
/* Original control maps for the RESONANT SKY implementation, not copies of
 * manufacturers' panel artwork. All guide strings and maps live in XIP.
 * Render 240x96 or smaller strips using the existing shared canvas. */
typedef struct {const char* title;const char* a;const char* b;const char* c;} rs_help_t;
static const rs_help_t rs_help_res[]={
 {"ALGO - Model (R1)","MODAL: RESONANT BARS AND PLATES.","SYMPATHY: COUPLED RINGING STRINGS.","STRING: DISPERSIVE, INHARMONIC TONES."},
 {"R1 model continued","FM VOICE: FM SYNTHESIS VOICE.","CHORDS: TUNED SYMPATHETIC STRINGS.","SELECT A MODEL WITH ALGO."},
 {"SELECT - Voices","CHOOSE 1, 2 OR 4 RINGING VOICES.","NEW NOTES CAN SHARE NATURAL TAILS.","MORE VOICES MAY USE MORE DSP."},
 {"OCT +/- - Frequency","TAP TO SHIFT ONE SEMITONE.","HOLD TO SHIFT BY AN OCTAVE.","KEYBOARD PITCH FOLLOWS THIS OFFSET."},
 {"K1 - Structure","CHANGES THE PHYSICAL MODEL.","MOVE FROM SIMPLE HARMONICS TOWARD","DIFFERENT MATERIAL AND STRING SHAPES."},
 {"K2 - Brightness","CONTROLS UPPER HARMONIC ENERGY.","LOW IS DARK AND SOFT; HIGH ADDS","BRIGHTER RESONANT PARTIALS."},
 {"K3 - Damping","CHANGES HOW RESONANCE DECAYS.","EXPLORE SHORT PERCUSSIVE STRIKES","OR LONG, SUSTAINED RINGING."},
 {"K4 - Position","MOVES THE VIRTUAL STRIKE POINT.","DIFFERENT POSITIONS EMPHASISE","DIFFERENT HARMONIC MODES."},
 {"Exciter","STRIKE: INTERNALLY TRIGGERED NOTES.","INPUT: EXCITE WITH ROUTED USB AUDIO.","ONSETS: TRIGGER FROM INPUT ATTACKS."},
 {"Resonator 2","SAME K1-K4 AND PITCH CONTROLS.","ITS STRING ENGINE HAS TWO FX STATES.","MIXER PROVIDES ITS SEPARATE LEVEL."},
 {"PLAY and routing","SEQUENCER OR ORBITER CAN STRIKE","AND PITCH EITHER RESONATOR.","EDIT OPENS THE MIXER."},
};
static const rs_help_t rs_help_sky[]={
 {"ALGO - Mode","GRANULAR: OVERLAPPING GRAINS.","STRETCH: ALTER TIME AND PITCH.","LOOPER: REPEAT CAPTURED MATERIAL."},
 {"Spectral mode","PROCESSES THE INPUT SPECTRUM.","USEFUL FOR SMEARED AND SUSTAINED","HARMONIC TEXTURES."},
 {"SELECT - Sky input","CONTROLS RESONATOR-TO-SKY LEVEL.","USB-TO-SKY LEVEL IS IN PREFERENCES.","USE MIXER FOR SKY OUTPUT LEVEL."},
 {"FX - Grains bank","K1 POSITION; K2 SIZE.","K3 DENSITY; K4 TEXTURE.","PRESS FX AGAIN FOR BLEND BANK."},
 {"K1 - Position","SELECTS A POINT IN RECORDED AUDIO.","MODULATE IT TO EXPLORE DIFFERENT","PARTS OF THE CAPTURE BUFFER."},
 {"K2 - Size","ADJUSTS THE GRAIN DURATION.","SHORT GRAINS SCATTER SOUND; LONG","GRAINS EXPOSE MORE OF THE SOURCE."},
 {"K3 - Density","CHANGES GRAIN SPACING AND RATE.","THE CENTRE GIVES SPARSE GRAINS.","MOVE EITHER WAY FOR MORE ACTIVITY."},
 {"K4 - Texture","CHANGES THE GRAIN ENVELOPE AND","DIFFUSION CHARACTER, FROM SHARP","FRAGMENTS TO SMOOTHED TEXTURES."},
 {"FX - Blend bank","K1 PITCH; K2 BLEND.","K3 STEREO SPREAD; K4 FEEDBACK.","FUNCTIONS VARY WITH SKY MODE."},
 {"K1 - Pitch","TRANSPOSES THE CAPTURED SOUND.","CENTRE KEEPS THE ORIGINAL PITCH.","TRY OCTAVES FOR LAYERED TEXTURES."},
 {"K2 - Blend","BALANCES DRY AND PROCESSED AUDIO.","USE THE MIXER TO SET OUTPUT LEVEL.","HIGHER BLEND FAVOURS THE EFFECT."},
 {"K3 - Stereo spread","WIDENS THE PROCESSED SOUND.","HIGHER VALUES DISTRIBUTE GRAINS","ACROSS THE STEREO FIELD."},
 {"K4 - Feedback","RETURNS PROCESSED AUDIO TO SKY.","INCREASE FOR EVOLVING ECHOES;","REDUCE IF TAILS BUILD UP TOO MUCH."},
 {"OCT+ - Freeze","STOPS RECORDING NEW INPUT.","PLAY FROM THE CAPTURED AUDIO.","PRESS OCT+ AGAIN TO RESUME."},
 {"Quality","GLO: CHOOSE HIGH OR LOW QUALITY,","STEREO OR MONO. THE BUFFER AND","PROCESSING CHARACTER CAN CHANGE."},
};
static const rs_help_t rs_help_orb[]={
 {"ALGO - BPM","SETS THE MAIN SEQUENCER TEMPO.","OCT +/- CHANGES TRANSPOSE.","PLAY RUNS THE GENERATOR."},
 {"T bank - K1 Rate","CLOCK SUBDIVISION FROM QUARTER","NOTES TO SIXTY-FOURTH NOTES.","TRIPLETS ARE ALSO AVAILABLE."},
 {"T bank - K2 Bias","CHANGES THE BALANCE OF RANDOM","TRIGGER EVENTS BETWEEN OUTPUTS.","EXPLORE ASYMMETRIC RHYTHMS."},
 {"T bank - K3 Jitter","CHANGES TIMING RANDOMNESS.","LOW IS TIGHT; HIGH IS IRREGULAR.","USE WITH RATE FOR RHYTHMIC VARIATION."},
 {"T bank - K4 Deja Vu","CONTROLS REUSE OF RANDOM EVENTS.","CENTRE LOCKS THE REMEMBERED LOOP.","MOVE AWAY TO INTRODUCE VARIATION."},
 {"X bank - K1 Spread","EXPANDS OR NARROWS THE RANGE","OF GENERATED PITCH/CV VALUES.","LOWER VALUES CLUSTER THE OUTPUT."},
 {"X bank - K2 Bias","MOVES THE RANDOM VALUE CENTRE.","USE IT TO SHIFT PITCH TENDENCIES","OR MODULATION EMPHASIS."},
 {"X bank - K3 Steps","SHAPES SMOOTH VERSUS STEPPED CV.","IN QUANTISED MODE IT SELECTS","NOTES FROM THE CHOSEN SCALE."},
 {"X bank - K4 Length","SETS THE DEJA VU MEMORY LENGTH.","SHORT LOOPS REPEAT QUICKLY.","LONG LOOPS GIVE LONGER PHRASES."},
 {"Steps bank","K1 STEPS; K2 SCALE.","K3 TRIGGER MODE SELECTS HOW","THE T OUTPUTS ARE GENERATED."},
 {"Deja Vu bank","SET REPEAT BEHAVIOUR FOR T AND X.","OTHER CONTROLS REQUEST CHANGES","TO THEIR REMEMBERED SEQUENCES."},
 {"Gate bank","K1 WIDTH; K2 RANDOM WIDTH.","K3 CV RANGE; K4 RESET.","ADJUST GATE SHAPE AND CV SPAN."},
 {"T1 / T2 / T3","T1 AND T3 SEND RANDOM GATES.","T2 PROVIDES THE CLOCK.","ROUTES CAN TRIGGER SOUND OR DRUMS."},
 {"X1 / X2 / X3","THREE PITCH OR MODULATION VALUES.","THEY FOLLOW THEIR T CLOCK LANES.","ROUTE EACH INDEPENDENTLY."},
 {"Y output","SLOW RANDOM MODULATION SOURCE.","ROUTE TO A PARAMETER INSTEAD OF","A NOTE OR TRIGGER."},
 {"SEQ - Orbiter routing","T AND X/Y EACH HAVE FOUR ROWS.","CHOOSE OFF OR A DESTINATION.","SEQ ALSO OPENS SOURCE ROUTING."},
 {"SELECT - Banks","SWITCH T, X, STEPS, DEJA VU","AND GATE SETTINGS. HIGHLIGHTED","KNOB NUMBERS SHOW ACTIVE CONTROLS."},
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
    cv_text(6,8,&FONT_O,"RAM / DSP: NATIVE BUILD ONLY",C_GRAY);
#endif
    cv_text(6,63,&FONT_O,"STATIC RESERVES, NOT LIVE USAGE.",C_GRAY);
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
    cv_text(6,5,&FONT_O,"MIDI AND CLOCK SOURCE",C_GRAY);
    cv_text(6,24,&FONT_O,"GRAINS: TRIGGER FROM KEYS",C_GRAY);
    cv_text(6,43,&FONT_O,"QUALITY: SKY AUDIO FORMAT",C_GRAY);
    cv_text(6,67,&FONT_O,"GLO: NEXT",C_WHITE);
    cv_blit(0,VIS_Y);
}

'''+s[end:]
    start=s.index('static void draw_route(void)')
    end=s.index('/* the steps:',start)
    s=s[:start]+'''static void draw_route(void){
    cv_begin(240,VIS_H,C_BG);
    cv_text(6,5,&FONT_O,"USB INPUT AND DIRECT OUTPUT LEVELS",C_GRAY);
    cv_text(6,25,&FONT_O,"EXCITER: RESONATOR 1 INPUT SOURCE",C_GRAY);
    cv_text(6,45,&FONT_O,"INSTRUMENT LEVELS: EDIT MIXER",C_GRAY);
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
                    const char* lines[]={a[j].a,a[j].b,a[j].c};
                    for(unsigned k=0;k<3;k++)for(const char* ch=lines[k];*ch;ch++)WCHECK(*ch>=32&&*ch<=90);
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
