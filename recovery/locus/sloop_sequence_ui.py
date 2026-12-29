#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 10M phase 1: SLOOP-style two-track pattern editing on the existing transport.

Step press/release and hold-to-edit behavior adapted from SLOOP (GPL-3.0),
isod89/sloop-fm1 at bac9c05ea7627449405aa10e48da21d75b6c8c56,
firmware/src/ui_layers.c (step_is_on, step_set, steps_held_edit).
Rendering is RESONANT SKY-specific. No new permanent pattern fields or DSP.
"""

def apply(app, rep):
    app=rep(app,'[P_SEQ] = { S_PATTERN, S_LENGTH, S_BPM, S_SWING, S_TRANSPOSE, S_NOTE, S_FLAGS },',
        '[P_SEQ] = { -1,-1,-1,S_NOTE,S_BPM,S_SWING,S_LENGTH },')
    app=rep(app,'[P_DRUM_SEQ] = { S_PATTERN, S_LENGTH, S_BPM, DSEQ_LANE, S_SWING, -1, -1 },',
        '[P_DRUM_SEQ] = { -1,-1,-1,DSEQ_LANE,S_BPM,S_SWING,S_LENGTH },')
    app=rep(app,'"Sequencer",','"Melody",')
    # Both screens use a two-strip grid. No framebuffer allocation.
    a=app.index(b"static void draw_steps(void)");b=app.index(b"\n}\n",a)+3
    app=app[:a]+GRID.encode()+app[b:]
    a=app.index(b"static void draw_drum_steps(void)");b=app.index(b"\n}\n",a)+3
    app=app[:a]+b"static void draw_drum_steps(void){rs_seq_grid(1);}\n"+app[b:]
    a=app.index(b"static void seq_keys(");b=app.index(b"/* ---- MIDI:",a)
    app=app[:a]+INPUT.encode()+app[b:]
    # The sequencer has one bank and owns its dedicated edit gestures.
    app=rep(app,'else if(!changing_page&&!changing_res_bank){','else if(!changing_page&&!changing_res_bank&&page!=P_SEQ&&page!=P_DRUM_SEQ){')
    app=rep(app,'if(changing_page){panel_bank=page==P_LOC_B?1:0;touched=-1;shown_page=-1;}',
        'if(changing_page){panel_bank=page==P_LOC_B?1:0;touched=-1;shown_page=-1;\n        if(page==P_SEQ||page==P_DRUM_SEQ){panel_values[10]=-1;panel_values[12]=panel_values[13]=0;}}')
    old='''    if (page == P_DRUM_SEQ) {
        for(int j=0;j<16;j++) if(in->keys_pressed & FW_BIT(WHITE[j])) {
            const int step=step_page*16+j;
            if(step<ed_pat()->length) ls_drums[ls_param[LS_PATTERN]&(LS_PATTERNS-1)][step]^=(uint8_t)(1u<<drum_lane);
        }
    } else if (page == P_SEQ)
        seq_keys(in);'''
    app=rep(app,old,'''    if (page==P_SEQ||page==P_DRUM_SEQ){
        if(!changing_page)seq_keys(in);
    }''')
    return app

GRID=r'''/* Stage 10M: SLOOP-inspired note and drum grids, original RS palette.
 * Two 240x76 strips fit the existing canvas. Cache only the displayed
 * page/step values in the mutually exclusive Sky/Orbiter panel cache. */
static void rs_seq_grid(int drums){
    const unsigned pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
    const ls_pattern_t* p=&ls_pat[pat];
    const int length=p->length<1?1:p->length>LS_STEPS?LS_STEPS:p->length;
    const int first=(step_page&&length>16)?16:0;
    const int pick=sel_step<0?0:sel_step>=length?length-1:sel_step;
    const int center=p->step[pick].note;
    const int low=center<5?0:center>122?116:center-5;
    const int playing=ls_param[LS_PLAY]&&ls_view.pattern==pat?ls_view.step:-1;
    uint32_t sig=2166136261u;
    sig=(sig^(uint32_t)(first+length*32+pick*2048+drum_lane*65536+(playing+1)*524288))*16777619u;
    for(int i=first;i<first+16;i++){
        const unsigned v=drums?ls_drums[pat][i]:(unsigned)p->step[i].note|((unsigned)p->step[i].flags<<8);
        sig=(sig^v)*16777619u;
    }
    if(shown_page==page&&(uint16_t)panel_values[0]==(uint16_t)sig&&(uint16_t)panel_values[1]==(uint16_t)(sig>>16))return;
    panel_values[0]=(int16_t)sig;panel_values[1]=(int16_t)(sig>>16);
    for(int half=0;half<2;half++){
        cv_begin(240,76,C_BG);
        const int rows=drums?4:6,h=drums?15:10;
        for(int r=0;r<rows;r++){
            const int row=half*rows+r,y=2+r*h;
            const int note=low+11-row;
            char label[12];
            if(drums)rs_fit(0,y,45,N_DLANE[row],row==drum_lane?RS_PANEL_CHAMP:C_GRAY);
            else if(r==0||r==3){note_name(label,note);rs_fit(0,y,45,label,C_GRAY);}
            for(int c=0;c<16;c++){
                const int i=first+c,x=47+c*12;
                const ls_step_t* s=&p->step[i];
                const int on=i<length&&(drums?((ls_drums[pat][i]>>row)&1u):((s->flags&LS_ON)&&s->note==note));
                const uint16_t shade=i>=length?RS_PANEL_SHADE:(c%4==0?RS_DIM_EDGE:C_LINE);
                cv_rect(x,y+1,10,h-2,shade);
                if(on)cv_rect(x+1,y+2,8,h-4,drums?(row==drum_lane?RS_PANEL_CHAMP:RS_PANEL_LILAC):((s->flags&LS_ACCENT)?RS_PANEL_CHAMP:RS_PANEL_JADE));
                if(i==playing)cv_rect(x,y,10,1,RS_PANEL_JADE);
                if(i==pick&&(!drums||row==drum_lane))cv_rect(x,y+h-2,10,1,RS_PANEL_CHAMP);
                /* Notes outside the local octave remain visible as edge ticks. */
                if(!drums&&i<length&&(s->flags&LS_ON)&&((row==0&&s->note>note)||(row==11&&s->note<note)))
                    cv_rect(x+2,y+2,6,2,RS_PANEL_LILAC);
            }
        }
        char label[24],num[8];
        if(!half){
            str_cpy(label,first?"17-32  OCT +/-":"1-16  OCT +/-",sizeof label);
            cv_text(5,60,&FONT_S,label,C_GRAY);
            cv_text(175,60,&FONT_S,"PRESET",C_GRAY);
        }else{
            str_cpy(label,"STEP ",sizeof label);fmt_int(num,pick+1);
            str_cpy(label+str_len(label),num,sizeof label-str_len(label));
            str_cpy(label+str_len(label),"  ",sizeof label-str_len(label));
            if(drums)str_cpy(label+str_len(label),N_DLANE[drum_lane],sizeof label-str_len(label));
            else{note_name(num,p->step[pick].note);str_cpy(label+str_len(label),num,sizeof label-str_len(label));}
            cv_text(5,60,&FONT_S,label,RS_PANEL_CHAMP);
            cv_text(158,60,&FONT_S,"HOLD: K1",C_GRAY);
        }
        cv_blit(0,88+half*76);
        le_prepare();
    }
}
static void draw_steps(void){rs_seq_grid(0);}
'''

INPUT=r'''/* Stage 10M: SLOOP press-to-set / release-to-remove semantics
 * adapted to the accepted single-note + eight-lane pattern representation.
 * Shared panel_values[10,12,13] are gesture state only while in these pages.
 * (No allocated RAM; re-entry invalidates the state.) */
static void seq_keys(const fw_input_t* in){
    const int drums=page==P_DRUM_SEQ;
    int pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
    int change=in->knob[FW_KNOB_PRESET];
    if(change){pat=(pat+change)%LS_PATTERNS;if(pat<0)pat+=LS_PATTERNS;prm_set(S_PATTERN,pat);}
    ls_pattern_t* p=ed_pat();
    int length=p->length<1?1:p->length>LS_STEPS?LS_STEPS:p->length;
    if(length<=16)step_page=0;
    if(sel_step<0||sel_step>=length)sel_step=0;
    const int edit=!drums&&(in->held&FW_BIT(FW_BTN_EDIT));
    if(edit){
        panel_values[12]=panel_values[13]=0;
        for(unsigned k=0;k<FW_KEYS;k++)if(in->keys_pressed&FW_BIT(k)){
            int n=(int)(FW_KEY_BASE_NOTE+k)+12*key_oct;
            ls_step_t* s=&p->step[sel_step];s->note=(uint8_t)(n<24?24:n>108?108:n);s->flags|=LS_ON;
            play_key(k);sel_step=(sel_step+1)%length;step_page=sel_step>>4;
        }
        return;
    }
    for(int j=0;j<(drums?8:2);j++)if(in->keys_pressed&FW_BIT(BLACK[j])){
        if(drums){if(drum_lane!=j){drum_lane=j;panel_values[12]=panel_values[13]=0;}}
        else if(j==0||length>16)step_page=j;
    }
    if(!drums){
        if(in->keys_pressed&FW_BIT(BLACK[8]))p->step[sel_step].flags^=LS_ACCENT;
        if(in->keys_pressed&FW_BIT(BLACK[9]))p->step[sel_step].flags^=LS_GRAIN;
        const int transpose=in->knob[FW_KNOB_ALGO];
        if(transpose)prm_set(S_TRANSPOSE,prm_get(S_TRANSPOSE)+transpose);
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
            const int pen=p->step[sel_step].note;
            sel_step=i;owned|=bit;
            if(on)pending|=bit;
            else{
                pending&=~bit;
                if(drums)ls_drums[pat][i]|=(uint8_t)(1u<<drum_lane);
                else{p->step[i].note=(uint8_t)pen;p->step[i].flags|=LS_ON;}
            }
        }
        if((owned&bit)&&((in->keys|in->keys_released)&FW_BIT(WHITE[j])))held|=bit;
    }
    const int ids[4]={drums?DSEQ_LANE:S_NOTE,S_BPM,S_SWING,S_LENGTH};
    for(int k=0;k<4;k++){
        const int d=in->knob[FW_KNOB_1+k];if(!d)continue;
        const int id=ids[k];
        const int delta=d*PRM[id].step*(d>2||d< -2?4:1);
        if(k==0&&held){
            if(drums){
                const int old=drum_lane;prm_set(id,old+delta);
                for(int j=0;j<16;j++)if(held&(1u<<j)){
                    const int i=step_page*16+j;
                    ls_drums[pat][i]=(uint8_t)((ls_drums[pat][i]&~(1u<<old))|(1u<<drum_lane));
                }
            }else for(int j=0;j<16;j++)if(held&(1u<<j)){
                const int i=step_page*16+j;int n=p->step[i].note+delta;
                p->step[i].note=(uint8_t)(n<24?24:n>108?108:n);sel_step=i;
            }
        }else prm_set(id,prm_get(id)+delta);
        pending&=~held;touched=k+3;touched_ms=in->ms;
    }
    length=p->length<1?1:p->length>LS_STEPS?LS_STEPS:p->length;
    for(int j=0;j<16;j++)if(in->keys_released&FW_BIT(WHITE[j])){
        const unsigned bit=1u<<j;const int i=step_page*16+j;
        if((pending&owned&bit)&&i<length){
            if(drums)ls_drums[pat][i]&=(uint8_t)~(1u<<drum_lane);
            else p->step[i].flags&=(uint8_t)~LS_ON;
        }
        pending&=~bit;owned&=~bit;
    }
    if(sel_step>=length)sel_step=length-1;
    if(length<=16&&step_page){step_page=0;pending=owned=0;}
    panel_values[12]=(int16_t)pending;panel_values[13]=(int16_t)owned;
}
static void key_leds(const fw_input_t* in){
    uint32_t mask=0;
    if((page==P_SEQ||page==P_DRUM_SEQ)&&!(page==P_SEQ&&(in->held&FW_BIT(FW_BTN_EDIT)))){
        const unsigned pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
        const ls_pattern_t* p=ed_pat();
        const int playing=ls_param[LS_PLAY]&&ls_view.pattern==pat;
        for(int i=0;i<16;i++){
            const int s=step_page*16+i;
            int on=s<p->length&&(page==P_DRUM_SEQ?(ls_drums[pat][s]&(1u<<drum_lane)):(p->step[s].flags&LS_ON));
            if(playing&&s==ls_view.step)on=!on;
            if(on)mask|=key_steps_bit(i);
        }
        mask|=FW_BIT(BLACK[page==P_DRUM_SEQ?drum_lane:step_page]);
    }else mask=in->keys;
    fw_leds_keys(mask);
}

'''
