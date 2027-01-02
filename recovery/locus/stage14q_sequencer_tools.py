# SPDX-License-Identifier: GPL-3.0-only
"""Sequencer navigation and in-place pattern tools, no new persistent or DSP state."""
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def apply_app(s):
    s=rep(s,'[DSEQ_LANE] = { "LANE", B_APP, A_DSEQ_LANE, F_ENUM, 0, 7, 1, N_DLANE }','[DSEQ_LANE] = { "STEP", B_APP, A_DSEQ_LANE, F_PLUS1, 0, LS_STEPS-1, 1, 0 }')
    s=rep(s,'case A_DSEQ_LANE: return drum_lane;','case A_DSEQ_LANE: return sel_step;')
    s=rep(s,'case A_DSEQ_LANE: drum_lane = (int)v; break;','case A_DSEQ_LANE: sel_step=(int)v<ed_pat()->length?(int)v:ed_pat()->length-1; break;')
    s=rep(s,'F_NOTE, 24, 108, 1, 0','F_NOTE, 12, 120, 1, 0')
    s=rep(s,'else if (page == P_RES)\n        str_cpy(s,"physical modeller",sizeof s);','''else if (page == P_RES)
        str_cpy(s,"physical modeller",sizeof s);
    else if(page==P_SEQ||page==P_DRUM_SEQ){
        str_cpy(s,"P",sizeof s);fmt_int(t,ls_param[LS_PATTERN]+1);
        str_cpy(s+str_len(s),t,sizeof s-str_len(s));
        if(playing&&ls_view.pattern!=ls_param[LS_PATTERN])str_cpy(s+str_len(s)," QUEUED",sizeof s-str_len(s));
        else if(playing){str_cpy(s+str_len(s),"  ",sizeof s-str_len(s));fmt_int(t,ls_view.step+1);str_cpy(s+str_len(s),t,sizeof s-str_len(s));}
    }''')
    s=rep(s,'sig=(sig^(uint32_t)(first+length*32+pick*2048+drum_lane*65536+(playing+1)*524288))*16777619u;','''sig=(sig^(uint32_t)(first+length*32+pick*2048+drum_lane*65536+(playing+1)*524288))*16777619u;
    sig=(sig^(uint32_t)(rs_edit_gesture+8*(ls_param[LS_PLAY]!=0)+16*pat))*16777619u;''')
    s=rep(s,'''            cv_text(5,59,&FONT_S,first?"17-32  OCT +/-":"1-16  OCT +/-",C_GRAY);
            rs_fit(101,60,84,"EDIT: MIXER",C_GRAY);
            cv_text(194,59,&FONT_O,"SAVE",C_GRAY);''','''            if(rs_edit_gesture){
                const char* hint=rs_edit_gesture==3?"OCT- again: clear":rs_edit_gesture==4?"OCT+ again: overwrite next":ls_param[LS_PLAY]?"stop to clear / copy / rotate":"K1 rotate   OCT- clear   OCT+ copy";
                cv_text((240-text_w(&FONT_O,hint))/2,59,&FONT_O,hint,RS_PANEL_CHAMP);
            }else{
                cv_text(5,59,&FONT_S,first?"17-32  OCT +/-":"1-16  OCT +/-",C_GRAY);
                rs_fit(113,59,126,drums?"SEL: DRUM":"SEL: STEP",C_GRAY);
            }''')
    s=rep(s,'rs_fit(143,76,96,"HOLD K1-3",C_GRAY);','rs_fit(143,76,96,"HOLD K2/3",C_GRAY);')
    # Reuse sequencer-only panel_values[11] as a manual-edit grace counter.
    # All bulk transforms are stopped, operate independently on flag partitions,
    # and rotate in place one cell at a time (no pattern-sized buffer).
    start=s.index('static void seq_keys(const fw_input_t* in){')
    end=s.index('static void key_leds(',start)
    s=s[:start]+r'''static void rs_seq_audition(unsigned pat,unsigned step,int drums){
    if(ls_param[LS_PLAY])return;
    if(drums){if(ls_drums[pat][step]&(1u<<drum_lane))le_drum_hit((unsigned)drum_lane,110);return;}
    const ls_step_t* cell=&ls_pat[pat].step[step];
    if(!(cell->flags&LS_ON))return;
    int n=project_clamp((int)cell->note+ls_param[LS_TRANSPOSE],12,120);
    if(rs_keyboard_r2)le_r2_event(n,1);
    else le_event(LE_EV_STRUM|((cell->flags&LS_ACCENT)?LE_EV_ACCENT:0)|((cell->flags&LS_GRAIN)?LE_EV_GRAIN:0),n);
}
static int rs_seq_wrap(int n,int len){n%=len;return n<0?n+len:n;}
static void rs_seq_move(unsigned pat,unsigned dst,unsigned src,int drums){
    ls_step_t* d=&ls_pat[pat].step[dst];const ls_step_t* s=&ls_pat[pat].step[src];
    const unsigned mask=drums?(LS_DRUM_RAT_MASK|LS_DRUM_ACCENT):(LS_ON|LS_ACCENT|LS_GRAIN|LS_MELODY_RAT_MASK);
    d->flags=(uint8_t)((d->flags&~mask)|(s->flags&mask));
    if(drums)ls_drums[pat][dst]=ls_drums[pat][src];else d->note=s->note;
}
static void rs_seq_rotate(unsigned pat,int delta,int drums){
    unsigned len=ls_pat[pat].length;
    if(!len||len>LS_STEPS||ls_param[LS_PLAY])return;
    unsigned n=(unsigned)rs_seq_wrap(delta,(int)len);
    /* Use the shorter direction, no temporary array. */
    int dir=n>len/2?-1:1;if(dir<0)n=len-n;
    const unsigned mask=drums?(LS_DRUM_RAT_MASK|LS_DRUM_ACCENT):(LS_ON|LS_ACCENT|LS_GRAIN|LS_MELODY_RAT_MASK);
    while(n--){
        unsigned edge=dir>0?len-1:0;
        ls_step_t cell=ls_pat[pat].step[edge];uint8_t hit=ls_drums[pat][edge];
        if(dir>0)for(unsigned i=len-1;i;i--)rs_seq_move(pat,i,i-1,drums);
        else for(unsigned i=0;i+1<len;i++)rs_seq_move(pat,i,i+1,drums);
        unsigned dst=dir>0?0:len-1;ls_step_t* d=&ls_pat[pat].step[dst];
        d->flags=(uint8_t)((d->flags&~mask)|(cell.flags&mask));
        if(drums)ls_drums[pat][dst]=hit;else d->note=cell.note;
    }
}
static void rs_seq_clear(unsigned pat,int drums){
    if(ls_param[LS_PLAY])return;
    const unsigned mask=drums?(LS_DRUM_RAT_MASK|LS_DRUM_ACCENT):(LS_ON|LS_ACCENT|LS_GRAIN|LS_MELODY_RAT_MASK);
    for(unsigned i=0;i<LS_STEPS;i++){
        ls_pat[pat].step[i].flags&=(uint8_t)~mask;
        if(drums)ls_drums[pat][i]=0;
    }
}
static void seq_keys(const fw_input_t* in){
    const int drums=page==P_DRUM_SEQ;
    unsigned pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
    ls_pattern_t* p=&ls_pat[pat];int length=p->length;
    if(length<1||length>LS_STEPS)return;
    if(sel_step<0||sel_step>=length)sel_step=0;
    if(length<=16)step_page=0;
    const int edit=(in->held&FW_BIT(FW_BTN_EDIT))!=0;
    if(edit){
        panel_values[12]=panel_values[13]=0;
        panel_values[11]=120;
        if(ls_param[LS_PLAY]&&rs_edit_gesture>2)rs_edit_gesture=2;
        const unsigned oct=in->pressed&(FW_BIT(FW_BTN_OCT_DOWN)|FW_BIT(FW_BTN_OCT_UP));
        if(oct){
            const unsigned action=oct==FW_BIT(FW_BTN_OCT_DOWN)?3:oct==FW_BIT(FW_BTN_OCT_UP)?4:2;
            if(ls_param[LS_PLAY]||action==2){rs_edit_gesture=2;return;}
            if(rs_edit_gesture==action&&panel_values[10]==(int)(pat*2+step_page)){
                if(action==3)rs_seq_clear(pat,drums);
                else{
                    unsigned dst=(pat+1u)&(LS_PATTERNS-1);
                    ls_pat[dst]=ls_pat[pat];
                    for(unsigned i=0;i<LS_STEPS;i++)ls_drums[dst][i]=ls_drums[pat][i];
                    prm_set(S_PATTERN,dst);sel_step=0;step_page=0;
                }
                rs_edit_gesture=2;
            }else{rs_edit_gesture=(uint8_t)action;panel_values[10]=(int16_t)(pat*2+step_page);}
            return;
        }
        int rotate=in->knob[FW_KNOB_1],transpose=in->knob[FW_KNOB_ALGO],grain=in->knob[FW_KNOB_4];
        if(rotate){rs_edit_gesture=2;rs_seq_rotate(pat,rotate,drums);}
        if(!drums&&transpose){rs_edit_gesture=2;prm_set(S_TRANSPOSE,prm_get(S_TRANSPOSE)+transpose);}
        if(!drums&&grain){rs_edit_gesture=2;if(grain>0)p->step[sel_step].flags|=LS_GRAIN;else p->step[sel_step].flags&=(uint8_t)~LS_GRAIN;}
        if(!drums)for(unsigned k=0;k<FW_KEYS;k++)if(in->keys_pressed&FW_BIT(k)){
            rs_edit_gesture=2;
            int n=(int)(FW_KEY_BASE_NOTE+k)+12*key_oct-ls_param[LS_TRANSPOSE];
            ls_step_t* cell=&p->step[sel_step];cell->note=(uint8_t)project_clamp(n,12,120);cell->flags|=LS_ON;
            play_key(k);sel_step=(sel_step+1)%length;step_page=sel_step>>4;
        }
        return;
    }
    const int algo=in->knob[FW_KNOB_ALGO],select=in->knob[FW_KNOB_SELECT];
    if(algo){
        pat=(unsigned)rs_seq_wrap((int)pat+algo,LS_PATTERNS);prm_set(S_PATTERN,pat);p=&ls_pat[pat];length=p->length;
        sel_step=0;step_page=0;panel_values[12]=panel_values[13]=0;panel_values[11]=120;
    }
    if(select){
        if(drums){drum_lane=rs_seq_wrap(drum_lane+select,8);if(!ls_param[LS_PLAY])le_drum_hit((unsigned)drum_lane,110);}
        else{sel_step=rs_seq_wrap(sel_step+select,length);step_page=sel_step>>4;rs_seq_audition(pat,(unsigned)sel_step,0);}
        panel_values[11]=120;panel_values[12]=panel_values[13]=0;
    }
    /* Explicit octave paging or editing temporarily suspends following.
       Do not move the keyboard grid underneath held keys. */
    if(in->pressed&(FW_BIT(FW_BTN_OCT_DOWN)|FW_BIT(FW_BTN_OCT_UP))){
        step_page=(in->pressed&FW_BIT(FW_BTN_OCT_UP))&&length>16;
        if((sel_step>>4)!=step_page)sel_step=step_page*16;
        panel_values[11]=120;panel_values[12]=panel_values[13]=0;
    }
    const int knobs=in->knob[FW_KNOB_1]||in->knob[FW_KNOB_2]||in->knob[FW_KNOB_3]||in->knob[FW_KNOB_4];
    if(in->keys||in->keys_released||knobs)panel_values[11]=120;
    else if(panel_values[11]>0)--panel_values[11];
    else if(ls_param[LS_PLAY]&&ls_view.pattern==pat&&length>16&&!panel_values[13]){
        int follow=ls_view.step>>4;
        if(follow!=step_page&&ls_view.step<length){step_page=follow;sel_step=ls_view.step;}
    }
    const int ctx=pat*2+step_page;
    if(panel_values[10]!=ctx){panel_values[10]=(int16_t)ctx;panel_values[12]=panel_values[13]=0;}
    uint16_t pending=(uint16_t)panel_values[12],owned=(uint16_t)panel_values[13];
    unsigned held=0;
    for(int j=0;j<16;j++){
        const unsigned bit=1u<<j;const int i=step_page*16+j;
        if(i>=length){pending&=~bit;owned&=~bit;continue;}
        if(in->keys_pressed&FW_BIT(WHITE[j])){
            const int on=drums?(ls_drums[pat][i]&(1u<<drum_lane)):(p->step[i].flags&LS_ON);
            const int pen=p->step[sel_step].note;sel_step=i;owned|=bit;
            if(on)pending|=bit;
            else{pending&=~bit;if(drums)ls_drums[pat][i]|=(uint8_t)(1u<<drum_lane);
                 else{p->step[i].note=(uint8_t)pen;p->step[i].flags|=LS_ON;}}
            rs_seq_audition(pat,(unsigned)i,drums);
        }
        if((owned&bit)&&((in->keys|in->keys_released)&FW_BIT(WHITE[j])))held|=bit;
    }
    for(int k=0;k<4;k++){
        const int d=in->knob[FW_KNOB_1+k];if(!d)continue;
        const int id=PAGE_PRM[page][k+3];
        const int delta=d*PRM[id].step*(d>2||d< -2?4:1);
        if(k==1&&held){
            const unsigned mask=drums?LS_DRUM_ACCENT:LS_ACCENT;
            for(int j=0;j<16;j++)if(held&(1u<<j)){
                sel_step=step_page*16+j;
                if(d>0)p->step[sel_step].flags|=(uint8_t)mask;else p->step[sel_step].flags&=(uint8_t)~mask;
            }
        }else if(k==2&&held){
            const unsigned shift=drums?LS_DRUM_RAT_SHIFT:LS_MELODY_RAT_SHIFT;
            for(int j=0;j<16;j++)if(held&(1u<<j)){
                sel_step=step_page*16+j;ls_step_t* cell=&p->step[sel_step];
                int n=(int)LS_RAT_COUNT(cell->flags,shift)+d;n=n<1?1:n>4?4:n;
                cell->flags=(uint8_t)((cell->flags&~(3u<<shift))|((unsigned)(n-1)<<shift));
            }
        }else if(k==0&&held&&!drums){
            for(int j=0;j<16;j++)if(held&(1u<<j)){
                sel_step=step_page*16+j;prm_set(id,prm_get(id)+delta);rs_seq_audition(pat,(unsigned)sel_step,0);
            }
        }else if(k==0&&drums){
            if(!held){sel_step=rs_seq_wrap(sel_step+d,length);step_page=sel_step>>4;rs_seq_audition(pat,(unsigned)sel_step,1);}
        }else{
            prm_set(id,prm_get(id)+delta);
            if(k==0)rs_seq_audition(pat,(unsigned)sel_step,0);
        }
        pending&=~held;touched=k+3;touched_ms=in->ms;
    }
    length=p->length;
    for(int j=0;j<16;j++)if(in->keys_released&FW_BIT(WHITE[j])){
        const unsigned bit=1u<<j;const int i=step_page*16+j;
        if((pending&owned&bit)&&i<length){
            if(drums){ls_drums[pat][i]&=(uint8_t)~(1u<<drum_lane);if(!ls_drums[pat][i])p->step[i].flags&=(uint8_t)~(LS_DRUM_RAT_MASK|LS_DRUM_ACCENT);}
            else p->step[i].flags&=(uint8_t)~(LS_ON|LS_GRAIN|LS_MELODY_RAT_MASK|LS_ACCENT);
        }
        pending&=~bit;owned&=~bit;
    }
    if(sel_step>=length)sel_step=length-1;
    if(length<=16&&step_page){step_page=0;pending=owned=0;}
    panel_values[12]=(int16_t)pending;panel_values[13]=(int16_t)owned;
}
'''+s[end:]
    s=rep(s,'        mask|=FW_BIT(BLACK[page==P_DRUM_SEQ?drum_lane:step_page]);','        /* White keys alone represent steps; SELECT selects the drum lane. */')
    s=rep(s,'else if(page==P_SEQ||page==P_DRUM){','else if(page==P_SEQ||page==P_DRUM_SEQ||page==P_DRUM){')
    s=rep(s,'(page==P_SEQ||page==P_DRUM)&&(in->held & FW_BIT(FW_BTN_EDIT))','(page==P_SEQ||page==P_DRUM_SEQ||page==P_DRUM)&&(in->held & FW_BIT(FW_BTN_EDIT))')
    # Let the sequencer own octave gestures; do not apply them a second time.
    s=rep(s,'if (page == P_SEQ || page == P_DRUM_SEQ)\n            step_page = 0;','if (page == P_SEQ || page == P_DRUM_SEQ)\n            { /* handled by seq_keys */ }')
    s=rep(s,'if (page == P_SEQ || page == P_DRUM_SEQ)\n            step_page = ed_pat()->length > 16;','if (page == P_SEQ || page == P_DRUM_SEQ)\n            { /* handled by seq_keys */ }')
    s=rep(s,'rs_record_target=RS_REC_OFF;\n    restore_core','rs_record_target=RS_REC_OFF;rs_edit_gesture=0;\n    restore_core')
    s=rep(s,'"Stage 14P",RS_PANEL_CHAMP','"Stage 14Q",RS_PANEL_CHAMP')
    return s
COMMAND='stage14qcheck'
PASS_TAG='STAGE14Q PASS'
TEST=r'''
    if(str_eq(cmd,"stage14qcheck")){
        #define QCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14Q fail line %d\n",__LINE__);abort();}}while(0)
        fw_input_t f={0};f.master=800;project_slot=0;QCHECK(project_load_slot());ls_param[LS_PLAY]=0;ls_param[LS_PATTERN]=0;
        page=P_SEQ;shown_page=-1;ls_pat[0].length=32;sel_step=0;step_page=0;panel_values[10]=-1;panel_values[11]=panel_values[12]=panel_values[13]=0;
        for(unsigned j=0;j<32;j++){ls_pat[0].step[j].note=(uint8_t)(40+j);ls_pat[0].step[j].flags=(uint8_t)(LS_ON|(j&1?LS_ACCENT:0)|(j&2?LS_DRUM_ACCENT:0));ls_drums[0][j]=(uint8_t)(1u<<(j&7));}
        f.knob[FW_KNOB_SELECT]=17;app_frame(&f);QCHECK(sel_step==17&&step_page==1&&ls_pat[0].step[17].note==57);
        f.knob[FW_KNOB_SELECT]=0;f.knob[FW_KNOB_ALGO]=1;app_frame(&f);QCHECK(ls_param[LS_PATTERN]==1&&sel_step==0);
        f.knob[FW_KNOB_ALGO]=-1;app_frame(&f);QCHECK(ls_param[LS_PATTERN]==0);f.knob[FW_KNOB_ALGO]=0;
        f.pressed=f.held=FW_BIT(FW_BTN_EDIT);app_frame(&f);f.pressed=0;f.knob[FW_KNOB_1]=1;app_frame(&f);
        QCHECK(ls_pat[0].step[0].note==71&&ls_pat[0].step[1].note==40&&ls_drums[0][1]==2&&!(ls_pat[0].step[1].flags&LS_DRUM_ACCENT));
        f.knob[FW_KNOB_1]=-1;app_frame(&f);QCHECK(ls_pat[0].step[0].note==40);
        f.knob[FW_KNOB_1]=0;f.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&f);QCHECK(rs_edit_gesture==4&&ls_param[LS_PATTERN]==0);
        f.pressed=0;app_frame(&f);f.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&f);QCHECK(ls_param[LS_PATTERN]==1&&ls_pat[1].length==32);
        for(unsigned j=0;j<32;j++)QCHECK(ls_pat[1].step[j].note==ls_pat[0].step[j].note&&ls_pat[1].step[j].flags==ls_pat[0].step[j].flags&&ls_drums[1][j]==ls_drums[0][j]);
        f.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&f);QCHECK(rs_edit_gesture==3&&ls_pat[1].step[0].flags&LS_ON);
        f.pressed=0;app_frame(&f);f.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&f);
        for(unsigned j=0;j<32;j++)QCHECK(!(ls_pat[1].step[j].flags&LS_ON)&&ls_drums[1][j]==ls_drums[0][j]&&(ls_pat[1].step[j].flags&LS_DRUM_ACCENT)==(ls_pat[0].step[j].flags&LS_DRUM_ACCENT));
        f.pressed=f.held=0;f.released=FW_BIT(FW_BTN_EDIT);app_frame(&f);QCHECK(page==P_SEQ);f.released=0;
        page=P_DRUM_SEQ;shown_page=-1;drum_lane=0;f.knob[FW_KNOB_SELECT]=3;app_frame(&f);QCHECK(drum_lane==3);
        f.knob[FW_KNOB_SELECT]=0;f.knob[FW_KNOB_1]=19;app_frame(&f);QCHECK(sel_step==19&&step_page==1);
        f.knob[FW_KNOB_1]=0;f.pressed=f.held=FW_BIT(FW_BTN_EDIT);app_frame(&f);
        f.pressed=0;f.knob[FW_KNOB_1]=-1;app_frame(&f);QCHECK(ls_drums[1][0]==2&&ls_pat[1].step[0].note==40);
        f.knob[FW_KNOB_1]=0;f.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&f);f.pressed=0;app_frame(&f);f.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&f);
        for(unsigned j=0;j<32;j++)QCHECK(!ls_drums[1][j]&&!(ls_pat[1].step[j].flags&(LS_DRUM_ACCENT|LS_DRUM_RAT_MASK)));
        f.pressed=f.held=0;f.released=FW_BIT(FW_BTN_EDIT);app_frame(&f);QCHECK(page==P_DRUM_SEQ);f.released=0;
        ls_param[LS_PATTERN]=0;ls_param[LS_PLAY]=1;ls_view.pattern=0;ls_view.step=20;panel_values[11]=0;step_page=0;
        app_frame(&f);QCHECK(step_page==1&&sel_step==20);
        f.knob[FW_KNOB_ALGO]=1;app_frame(&f);QCHECK(ls_param[LS_PATTERN]==1&&ls_view.pattern==0&&ls_param[LS_PLAY]);f.knob[FW_KNOB_ALGO]=0;
        f.pressed=f.held=FW_BIT(FW_BTN_EDIT);app_frame(&f);f.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&f);app_frame(&f);QCHECK(ls_pat[0].step[0].flags&LS_ON&&rs_edit_gesture==2);
        f.pressed=f.held=0;f.released=FW_BIT(FW_BTN_EDIT);app_frame(&f);ls_param[LS_PLAY]=0;f.released=0;
        f.pressed=FW_BIT(FW_BTN_EDIT);f.held=f.pressed;app_frame(&f);f.pressed=f.held=0;f.released=FW_BIT(FW_BTN_EDIT);app_frame(&f);QCHECK(page==P_MIXER);
        /* Real audio events from navigation, and real worker pattern boundary. */
        memset(&f,0,sizeof f);f.master=800;page=P_SEQ;shown_page=-1;
        ls_param[LS_PATTERN]=0;ls_pat[0].length=4;ls_pat[1].length=4;sel_step=0;step_page=0;rs_keyboard_r2=0;
        ls_clock_mode=0;ls_param[LS_CHANCE]=0;ls_param[LS_BPM]=120;ls_param[LS_SWING]=0;
        ls_pat[0].step[1].flags|=LS_ON;host_frames(8);
        uint8_t before=le_visual_res_hit;f.knob[FW_KNOB_SELECT]=1;app_frame(&f);f.knob[FW_KNOB_SELECT]=0;host_frames(5);
        QCHECK(le_visual_res_hit!=before&&sel_step==1);
        page=P_DRUM_SEQ;drum_lane=0;le_drum_part[1]=100;le_drum_volume=1000;host_frames(3);
        before=le_visual_drum_hit[1];f.knob[FW_KNOB_SELECT]=1;app_frame(&f);f.knob[FW_KNOB_SELECT]=0;host_frames(5);QCHECK(le_visual_drum_hit[1]!=before);
        ls_transport_reset++;ls_param[LS_PLAY]=1;host_frames(3);QCHECK(ls_view.pattern==0);
        f.knob[FW_KNOB_ALGO]=1;app_frame(&f);f.knob[FW_KNOB_ALGO]=0;QCHECK(ls_param[LS_PATTERN]==1&&ls_view.pattern==0);
        host_frames(50);QCHECK(ls_view.pattern==1);ls_param[LS_PLAY]=0;
        puts("STAGE14Q PASS navigation, in-place rotation, confirmed copy and clear, independent tracks, follow, actual queue and audition, mixer tap");
        #undef QCHECK
    }
'''
try:import stage14p_recording as previous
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
