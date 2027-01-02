# SPDX-License-Identifier: GPL-3.0-only
"""Keyboard recording with live step quantization and stopped step entry."""
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def apply_app(s):
    s=rep(s,'static int sel_step;','''/* Transient UI state only; no project format or DSP pool changes. */
enum {RS_REC_OFF,RS_REC_R1,RS_REC_R2,RS_REC_DRUM};
static uint8_t rs_record_target,rs_record_step,rs_record_pat,rs_record_wait,rs_record_play;
static uint32_t rs_record_seen;
static int sel_step;''')
    s=rep(s,'int i,j;\n    restore_core(&p->core);','int i,j;\n    rs_record_target=RS_REC_OFF;\n    restore_core(&p->core);')
    s=rep(s,'static void draw_header(void)','''static void rs_record_status(char s[24]){
    char n[8];const int playing=ls_param[LS_PLAY]!=0;
    str_cpy(s,playing?"REC LIVE ":"REC STEP ",24);
    fmt_int(n,1+(playing?(rs_record_wait?0:ls_view.step):rs_record_step));
    str_cpy(s+str_len(s),n,24-str_len(s));
}
static void draw_header(void)''')
    s=rep(s,'if(page==P_PROJECT) str_cpy(s,"PRESETS",sizeof s);','''if(rs_record_target)rs_record_status(s);
    else if(page==P_RES2)str_cpy(s,"STRING MACHINE",sizeof s);
    else if(page==P_PROJECT) str_cpy(s,"PRESETS",sizeof s);''')
    s=rep(s,'page==P_RES&&str_eq(s,"physical modeller")?RGB(178,162,226):playing ? C_WARM : C_GRAY','rs_record_target?C_WARM:((page==P_RES&&str_eq(s,"physical modeller"))||page==P_RES2)?RGB(178,162,226):playing ? C_WARM : C_GRAY')
    s=rep(s,'if (playing&&page!=P_RES)','if (playing&&page!=P_RES&&!rs_record_target)')
    s=rep(s,'const char* title="STRING MACHINE";\n        cv_text(232-text_w(&FONT_S,title),4,&FONT_S,title,RS_PANEL_LILAC);','''char title[24];if(rs_record_target)rs_record_status(title);else str_cpy(title,"STRING MACHINE",sizeof title);
        cv_text(232-text_w(&FONT_S,title),4,&FONT_S,title,rs_record_target?C_WARM:RS_PANEL_LILAC);''')
    s=rep(s,'if(page==P_PROJECT||!rs_banner_active||project_active<0)return;','if(rs_record_target||page==P_PROJECT||!rs_banner_active||project_active<0)return;')
    s=rep(s,'/* Stage 10M: SLOOP press-to-set','''/* An onset is captured in one grid cell. Live mode writes the currently
 * sounding step; stopped mode advances once per onset frame. The current
 * sequencer pattern is published by the audio worker, not the next selection.
 * Only captured cells and the target's source selector are changed. */
static unsigned rs_record_for_page(void){
    return page==P_RES?RS_REC_R1:page==P_RES2?RS_REC_R2:page==P_DRUM?RS_REC_DRUM:RS_REC_OFF;
}
static void rs_record_control(const fw_input_t* in,int was_playing){
    if(rs_record_target&&((in->pressed&FW_BIT(FW_BTN_SAVE))||rs_record_for_page()!=rs_record_target)){
        rs_record_target=RS_REC_OFF;shown_page=-1;
    }
    if((in->pressed&FW_BIT(FW_BTN_REC))&&!(in->pressed&FW_BIT(FW_BTN_SAVE))){
        if(rs_record_target){rs_record_target=RS_REC_OFF;shown_page=-1;return;}
        if(page==P_SEQ)page=rs_keyboard_r2?P_RES2:P_RES;
        else if(page==P_DRUM_SEQ)page=P_DRUM;
        rs_record_target=(uint8_t)rs_record_for_page();
        if(rs_record_target){
            rs_record_step=0;rs_record_pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
            rs_record_seen=ls_view.steps;rs_record_wait=!was_playing;
            rs_record_play=ls_param[LS_PLAY]!=0;shown_page=-1;
        }
    }
    if(!rs_record_target)return;
    const int play=ls_param[LS_PLAY]!=0;
    if(!play){
        unsigned pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
        if(rs_record_play||rs_record_pat!=pat){rs_record_step=0;rs_record_pat=(uint8_t)pat;}
        rs_record_seen=ls_view.steps;rs_record_wait=1;
    }else if(rs_record_wait&&ls_view.steps!=rs_record_seen)rs_record_wait=0;
    rs_record_play=(uint8_t)play;
}
static void rs_record_keys(const fw_input_t* in){
    unsigned hits=0,key=FW_KEYS;
    if(rs_record_target==RS_REC_DRUM){
        for(unsigned j=0;j<8;j++)if(in->keys_pressed&(FW_BIT(WHITE[j])|FW_BIT(WHITE[j+8])))hits|=1u<<j;
        if(!hits)return;
    }else{
        for(unsigned k=0;k<FW_KEYS;k++)if(in->keys_pressed&FW_BIT(k)){key=k;break;}
        if(key==FW_KEYS)return;
    }
    const int play=ls_param[LS_PLAY]!=0;
    unsigned pat=rs_record_pat,step=rs_record_step;
    if(play){
        if(rs_record_wait){pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);step=0;}
        else{
            uint32_t epoch=ls_view.steps;
            pat=ls_view.pattern;step=ls_view.step;
            if(epoch!=ls_view.steps){pat=ls_view.pattern;step=ls_view.step;}
        }
    }
    pat&=LS_PATTERNS-1;
    unsigned len=ls_pat[pat].length;
    if(!len||len>LS_STEPS)return;
    if(step>=len)step=0;
    if(rs_record_target==RS_REC_DRUM){
        ls_drums[pat][step]|=(uint8_t)hits;
        if(prm_get(O_DRUM)!=1)prm_set(O_DRUM,1);
        for(unsigned j=0;j<8;j++)if(hits&(1u<<j))le_drum_hit(j,110);
    }else{
        ls_step_t* cell=&ls_pat[pat].step[step];
        int n=(int)(FW_KEY_BASE_NOTE+key)+12*key_oct-ls_param[LS_TRANSPOSE];
        cell->note=(uint8_t)project_clamp(n,12,120);
        RING_PUBLISH();
        cell->flags|=LS_ON;
        if(rs_record_target==RS_REC_R2)rs_r2_standard|=3u;
        else {if(prm_get(O_STRUM)!=0)prm_set(O_STRUM,0);if(prm_get(O_PITCH)!=0)prm_set(O_PITCH,0);}
        play_key(key);
    }
    if(!play){rs_record_step=(uint8_t)((step+1)%len);sel_step=rs_record_step;step_page=sel_step>>4;}
}

/* Stage 10M: SLOOP press-to-set''')
    s=rep(s,'    if (in->pressed & FW_BIT(FW_BTN_PLAY))\n','    const int rs_was_playing=ls_param[LS_PLAY]!=0;\n    if (in->pressed & FW_BIT(FW_BTN_PLAY))\n')
    s=rep(s,'    ++ls_view.arp_epoch;RING_PUBLISH();','    rs_record_control(in,rs_was_playing);\n    ++ls_view.arp_epoch;RING_PUBLISH();')
    s=rep(s,'(musical_keys?in->keys&0x07ffffffu:0u)','(musical_keys&&!rs_record_target?in->keys&0x07ffffffu:0u)')
    s=rep(s,'    if (!rs_help_page(page)&&page!=P_SYSTEM&&!panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_REC)))\n        le_param[LP_LOC_FREEZE] = (int16_t)!le_param[LP_LOC_FREEZE];\n','')
    s=rep(s,'    if((page==P_SEQ||page==P_DRUM_SEQ)&&!seq_route_edit){','    if(rs_record_target)rs_record_keys(in);\n    else if((page==P_SEQ||page==P_DRUM_SEQ)&&!seq_route_edit){')
    s=rep(s,'fw_led_button(FW_BTN_REC, !panel_is_sky(page) && le_param[LP_LOC_FREEZE] != 0);','fw_led_button(FW_BTN_REC, rs_record_target!=RS_REC_OFF);')
    s=rep(s,'"Stage 14O",RS_PANEL_CHAMP','"Stage 14P",RS_PANEL_CHAMP')
    return s

COMMAND='stage14pcheck'
PASS_TAG='STAGE14P PASS'
TEST=r'''
    if(str_eq(cmd,"stage14pcheck")){
        #define PCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14P fail line %d\n",__LINE__);abort();}}while(0)
        fw_input_t f={0};project_slot=0;PCHECK(project_load_slot());
        ls_param[LS_PLAY]=0;ls_param[LS_PATTERN]=0;ls_param[LS_TRANSPOSE]=7;key_oct=0;
        ls_pat[0].length=4;for(unsigned i=0;i<4;i++){ls_pat[0].step[i].flags=0;ls_drums[0][i]=0;}
        ls_drums[0][0]=128;page=P_RES;f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);
        PCHECK(rs_record_target==RS_REC_R1&&rs_record_step==0);
        f.pressed=0;f.keys=f.keys_pressed=FW_BIT(0);app_frame(&f);
        PCHECK(ls_pat[0].step[0].note==FW_KEY_BASE_NOTE-7&&ls_pat[0].step[0].flags&LS_ON&&ls_drums[0][0]==128&&rs_record_step==1);
        f.keys_pressed=0;app_frame(&f);PCHECK(rs_record_step==1);
        f.keys=f.keys_pressed=FW_BIT(2);app_frame(&f);PCHECK(rs_record_step==2&&ls_pat[0].step[1].note==FW_KEY_BASE_NOTE+2-7);
        f.keys=f.keys_pressed=0;f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);PCHECK(!rs_record_target);
        page=P_DRUM;app_frame(&f);PCHECK(rs_record_target==RS_REC_DRUM&&rs_record_step==0);
        f.pressed=0;f.keys=f.keys_pressed=FW_BIT(WHITE[0])|FW_BIT(WHITE[8])|FW_BIT(WHITE[2]);app_frame(&f);
        PCHECK(ls_drums[0][0]==133&&rs_record_step==1&&ls_pat[0].step[0].note==FW_KEY_BASE_NOTE-7);
        f.keys=f.keys_pressed=FW_BIT(BLACK[0]);app_frame(&f);PCHECK(rs_record_step==1);
        f.keys=f.keys_pressed=0;f.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&f);PCHECK(ls_param[LS_PLAY]&&rs_record_wait);
        f.pressed=0;ls_view.steps++;ls_view.pattern=1;ls_view.step=3;ls_pat[1].length=4;
        ls_drums[1][3]=0;f.keys=f.keys_pressed=FW_BIT(WHITE[3]);app_frame(&f);
        PCHECK(ls_drums[1][3]==8&&ls_drums[0][0]==133&&prm_get(O_DRUM)==1);
        f.keys=f.keys_pressed=0;f.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&f);PCHECK(!ls_param[LS_PLAY]&&rs_record_step==0);
        f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);PCHECK(!rs_record_target);
        page=P_RES2;app_frame(&f);PCHECK(rs_record_target==RS_REC_R2);
        f.pressed=0;f.keys=f.keys_pressed=FW_BIT(4);app_frame(&f);
        PCHECK((rs_r2_standard&3)==3&&ls_pat[0].step[0].note==FW_KEY_BASE_NOTE+4-7&&ls_drums[0][0]==133);
        /* Actual looping transport and storage, independent of live audition. */
        f.keys=f.keys_pressed=0;f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);PCHECK(!rs_record_target);
        project_slot=64;PCHECK(project_save());
        ls_drums[0][0]=0;ls_pat[0].step[0].note=0;
        PCHECK(project_load_slot()&&ls_drums[0][0]==133&&ls_pat[0].step[0].note==FW_KEY_BASE_NOTE+4-7);
        ls_clock_mode=0;ls_param[LS_CHANCE]=0;ls_param[LS_BPM]=120;ls_param[LS_PATTERN]=0;
        le_drum_volume=1000;for(unsigned j=0;j<8;j++)le_drum_part[j]=100;
        host_frames(20);
        uint8_t drum_before=le_visual_drum_hit[0],res_before=le_visual_res_hit;
        ls_param[LS_PLAY]=1;host_frames(12);
        PCHECK(le_visual_drum_hit[0]!=drum_before&&le_visual_res_hit!=res_before);
        ls_param[LS_PLAY]=0;host_frames(2);
        page=P_RES;f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);PCHECK(rs_record_target==RS_REC_R1);
        f.pressed=0;f.knob[FW_KNOB_PRESET]=1;app_frame(&f);PCHECK(!rs_record_target&&!ls_param[LS_PLAY]);
        f.knob[FW_KNOB_PRESET]=0;page=P_LOC_A;int freeze=le_param[LP_LOC_FREEZE];f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);PCHECK(!rs_record_target&&le_param[LP_LOC_FREEZE]==freeze);
        puts("STAGE14P PASS stopped melody and drum, live pattern capture, routing, replay, save/load, disarm, freeze isolation");
        #undef PCHECK
    }
'''
try:import stage14o_gritty_drive as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=previous.HOST+TEST
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
    GRITTY_SLOTS=previous.GRITTY_SLOTS
    PATCHES_DRIVE=previous.PATCHES_DRIVE
