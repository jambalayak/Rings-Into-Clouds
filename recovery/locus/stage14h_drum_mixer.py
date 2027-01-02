# SPDX-License-Identifier: GPL-3.0-only
"""Eight independently mixed drum lanes; preserve existing factory and storage ABI."""
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def apply_header(s):
    return rep(s,'extern volatile int16_t le_drum_kit, le_drum_send, le_drum_volume;','extern volatile int16_t le_drum_kit, le_drum_send, le_drum_volume;\n/* 0..100 gain, bit 7 mute. Main producer; copied into ordered audio tick. */\nextern volatile uint8_t le_drum_part[8];')
def apply_engine(s):
    s=rep(s,'uint8_t drum_velocity[8], drum_kit;','uint8_t drum_velocity[8], drum_kit, drum_gain[8];')
    s=rep(s,'uint8_t velocity[DV_NLANE];','uint8_t velocity[DV_NLANE], gain[DV_NLANE];')
    s=rep(s,'        dv_param_t p;\n        dv_default(&p,kit','        d->gain[i]=100;\n        dv_param_t p;\n        dv_default(&p,kit')
    s=rep(s,'static void rs_drums_render(rs_drums_t *d, int32_t out[48]) {','static void rs_drums_render(rs_drums_t *d, int32_t out[48], const uint8_t target[8]) {')
    s=rep(s,'            if (!v->live && !v->trig) continue;\n            const dv_coef_t *c=&d->coef[lane];','''            // Smooth at control-block rate; idle voices adopt target immediately.
            unsigned g=d->gain[lane], want=target[lane];
            if (!v->live && !v->trig) { d->gain[lane]=(uint8_t)want; continue; }
            if(g<want)g=std::min(g+8u,want);
            else if(g>want)g=g-want>8u?g-8u:want;
            d->gain[lane]=(uint8_t)g;
            const dv_coef_t *c=&d->coef[lane];''')
    s=rep(s,'            for (unsigned i=0;i<CTL;i++)\n                out[off+i]+=d->sample[i]*(int32_t)d->velocity[lane]/127;','''            // Preserve the old integer rounding exactly at unity. Do not stop
            // voice/hat-choke state when muted; only remove its audio contribution.
            if(g==100){
                for (unsigned i=0;i<CTL;i++)
                    out[off+i]+=d->sample[i]*(int32_t)d->velocity[lane]/127;
            }else if(g){
                for (unsigned i=0;i<CTL;i++){
                    int32_t v=d->sample[i]*(int32_t)d->velocity[lane]/127;
                    out[off+i]+=v*(int32_t)g/100;
                }
            }''')
    s=rep(s,'  for (unsigned j=0;j<8;++j) lt->drum_velocity[j]=0;','''  for (unsigned j=0;j<8;++j){
    lt->drum_velocity[j]=0;
    unsigned p=le_drum_part[j];
    lt->drum_gain[j]=(uint8_t)((p&128u)?0u:std::min(p,100u));
  }''')
    s=rep(s,'      drum_kit=lt.drum_kit;','      drum_kit=lt.drum_kit;\n      memcpy(drum_track.gain,lt.drum_gain,8);')
    s=rep(s,'      if(lt.drum_velocity[j] && !(j==4 && lt.drum_velocity[3])){','''      if(!drum_track.voice[j].live&&!drum_track.voice[j].trig)
        drum_track.gain[j]=lt.drum_gain[j];
      if(lt.drum_velocity[j] && !(j==4 && lt.drum_velocity[3])){''')
    s=rep(s,'rs_drums::rs_drums_render(&drum_track,drum_pcm);','rs_drums::rs_drums_render(&drum_track,drum_pcm,lt.drum_gain);')
    s=rep(s,'volatile int16_t le_drum_kit, le_drum_send, le_drum_volume;','volatile int16_t le_drum_kit, le_drum_send, le_drum_volume;\nvolatile uint8_t le_drum_part[8] FW_POOL;')
    s=rep(s,'  le_drum_kit = 0; le_drum_send = 0; le_drum_volume = 800;','  le_drum_kit = 0; le_drum_send = 0; le_drum_volume = 800;\n  for(unsigned j=0;j<8;j++)le_drum_part[j]=100;')
    return s

def apply_app(s):
    s=rep(s,'static int drum_lane;','static int drum_lane;\nstatic uint8_t rs_drum_selected;')
    # Existing V10 legacy ORB-learning bytes 0..11 were zeroed on capture; byte
    # 72 remains untouched. Keep the factory ABI/record size and migration logic.
    s=rep(s,'static void capture_extra(project_t* p)','''/* Tagged extension in previously unused project bytes. No record-size change;
       older firmware and old factory/user records retain unity/unmuted defaults. */
static void rs_drum_capture(project_t* p){
    uint8_t* d=p->orb_learning;
    d[0]='D';d[1]='R';d[2]='M';d[3]=1;
    for(unsigned i=0;i<8;i++)d[4+i]=le_drum_part[i];
}
static void rs_drum_restore(const project_t* p){
    const uint8_t* d=p->orb_learning;
    unsigned valid=d[0]=='D'&&d[1]=='R'&&d[2]=='M'&&d[3]==1;
    for(unsigned i=0;i<8;i++){
        unsigned v=d[4+i];
        le_drum_part[i]=(uint8_t)(valid&&(v&127u)<=100u?v:100u);
    }
}
static void capture_extra(project_t* p)''')
    s=rep(s,'    for(i=0;i<LS_PATTERNS;i++)for(j=0;j<LS_STEPS;j++)p->drums[i][j]=ls_drums[i][j];','    rs_drum_capture(p);\n    for(i=0;i<LS_PATTERNS;i++)for(j=0;j<LS_STEPS;j++)p->drums[i][j]=ls_drums[i][j];')
    s=rep(s,'    le_drum_send=project_clamp(p->drum_send,0,1000);le_rev_monitor=0;','    le_drum_send=project_clamp(p->drum_send,0,1000);le_rev_monitor=0;\n    rs_drum_restore(p);')
    s=rep(s,'"EDIT: PADS"','"HOLD EDIT: PADS"')
    s=rep(s,'static void draw_rs_drums(void){','''static void rs_drum_controls(void){
    static const char* const labels[]={"KIT","LEVEL","REV SEND","PART LVL"};
    const int v[]={prm_get(D_KIT),prm_get(D_VOLUME),prm_get(D_SEND),(le_drum_part[rs_drum_selected]&127u)*10};
    cv_begin(240,70,C_BG);
    const int hot=fm1_ms-touched_ms<1500u?touched:-1;
    for(unsigned k=0;k<4;k++){
        int x=60*(int)k;
        uint16_t c=hot==(int)k?RS_PANEL_CHAMP:RS_PANEL_JADE;
        cv_text(x+(60-text_w(&FONT_O,labels[k]))/2,4,&FONT_O,labels[k],C_WHITE);
        rs_knob_number(x+2,21,k+1,c);
        char value[16];
        if(!k){str_cpy(value,N_DRUM_KIT[v[k]],sizeof value);}
        else {rs_dial(x+30,32,11,v[k],0,1000,c,1);fmt_int(value,v[k]/10);}
        rs_fit(x+1,51,58,value,C_WHITE);
    }
    cv_blit(0,24);le_prepare();
}
static void draw_rs_drums(void){''')
    # Change only the drum renderer, not the common visualizers.
    a=s.index('static void draw_rs_drums(void){')
    b=s.index('static void draw_rs_reverb(void){',a)
    t=s[a:b]
    t=rep(t,'    cv_begin(240,VIS_H,C_BG);','    cv_begin(240,116,C_BG);')
    t=rep(t,'        int x=30+(j%4)*60,y=15+(j/4)*47;','''        int x=30+(j%4)*60,y=19+(j/4)*55;
        unsigned muted=le_drum_part[j]&128u;
        if(j==rs_drum_selected){
            cv_rect(x-28,y-17,56,1,RS_PANEL_CHAMP);cv_rect(x-28,y+31,56,1,RS_PANEL_CHAMP);
            cv_rect(x-28,y-17,1,49,RS_PANEL_CHAMP);cv_rect(x+27,y-17,1,49,RS_PANEL_CHAMP);
        }''')
    t=rep(t,'uint16_t c=rs_tint(j<3?RS_V_GOLD:j<5?RS_V_LAV:RS_V_JADE,60+e*4);','uint16_t c=rs_tint(j<3?RS_V_GOLD:j<5?RS_V_LAV:RS_V_JADE,muted?24:60+e*4);')
    t=rep(t,'        rs_fit(x-26,y+17,56,names[j],e?RS_PANEL_CHAMP:C_GRAY);','''        rs_fit(x-26,y+15,52,names[j],muted?RS_DIM_TEXT:j==rs_drum_selected||e?RS_PANEL_CHAMP:C_GRAY);
        if(muted)cv_text(x+17,y-15,&FONT_T,"M",RS_PANEL_CHAMP);''')
    t=rep(t,'    cv_blit(0,VIS_Y);','''    cv_blit(0,94);le_prepare();
    cv_begin(240,30,C_BG);
    cv_text(6,3,&FONT_O,"SELECT: PART",C_GRAY);
    cv_text(6,17,&FONT_O,"OCT-: MUTE   OCT+: UNMUTE",C_GRAY);
    cv_blit(0,210);le_prepare();''')
    s=s[:a]+t+s[b:]
    s=rep(s,'    if(page==P_PROJECT){draw_project();shown_page=page;return;}','''    if(page==P_DRUM){
        if(shown_page!=page||frame_n%3u==0u) {rs_drum_controls();draw_rs_drums();}
        shown_page=page;le_prepare();return;
    }
    if(page==P_PROJECT){draw_project();shown_page=page;return;}''')
    s=rep(s,'    if(page==P_RES||page==P_RES2||panel_is_orbiter(page))res_octave(in,prior_page!=page);\n    else {','''    if(page==P_RES||page==P_RES2||panel_is_orbiter(page))res_octave(in,prior_page!=page);
    else if(page==P_DRUM){
        res_oct_state=0;
        if(prior_page==page){
            int d=in->knob[FW_KNOB_SELECT];
            if(d){rs_drum_selected=(uint8_t)((rs_drum_selected+d%8+8)%8);shown_page=-1;touched=-1;}
            if(in->pressed&FW_BIT(FW_BTN_OCT_DOWN)){le_drum_part[rs_drum_selected]|=128u;shown_page=-1;}
            if(in->pressed&FW_BIT(FW_BTN_OCT_UP)){le_drum_part[rs_drum_selected]&=127u;shown_page=-1;}
        }
    }else {''')
    s=rep(s,'    if(page==P_VIS){\n        if(!changing_page)rs_living_input(in);','''    if(page==P_DRUM){
        if(!changing_page){
            static const int ids[]={D_KIT,D_VOLUME,D_SEND};
            for(unsigned k=0;k<4;k++){
                int d=in->knob[FW_KNOB_1+k];if(!d)continue;
                if(k<3){int id=ids[k];prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));}
                else{
                    unsigned v=le_drum_part[rs_drum_selected];
                    le_drum_part[rs_drum_selected]=(uint8_t)((v&128u)|project_clamp((int)(v&127u)+d,0,100));
                }
                touched=k;touched_ms=in->ms;shown_page=-1;
            }
        }
    }else if(page==P_VIS){
        if(!changing_page)rs_living_input(in);''')
    s=rep(s,'"Stage 14G",RS_PANEL_CHAMP','"Stage 14H",RS_PANEL_CHAMP')
    return s

def patch(s):return apply_app(previous.patch(s))
def engine_patch(s):return apply_engine(previous.engine_patch(s))
def header_patch(s):return apply_header(previous.header_patch(s))
COMMAND="stage14hcheck"
PASS_TAG="STAGE14H PASS"
TEST=r'''
    if(str_eq(cmd,"stage14hcheck")){
        #define DCHECK(c) do {if(!(c)){fprintf(stderr,"Stage14H line %d selected %u\n",__LINE__,rs_drum_selected);abort();}}while(0)
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        project_slot=rs_category_slot(0);DCHECK(project_load_slot());
        for(unsigned i=0;i<8;i++)DCHECK(le_drum_part[i]==100);
        page=P_DRUM;rs_drum_selected=0;shown_page=-1;
        int octave=key_oct;
        for(unsigned i=0;i<8;i++){
            DCHECK(rs_drum_selected==i);
            in.knob[FW_KNOB_4]=-((int)i+1);app_frame(&in);in.knob[FW_KNOB_4]=0;
            DCHECK(le_drum_part[i]==99-i);
            in.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&in);in.pressed=0;
            DCHECK(le_drum_part[i]==(128u|(99-i))&&key_oct==octave);
            in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);in.pressed=0;
            DCHECK(le_drum_part[i]==99-i&&key_oct==octave);
            in.knob[FW_KNOB_SELECT]=1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        }
        DCHECK(rs_drum_selected==0);
        in.knob[FW_KNOB_SELECT]=-1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        DCHECK(rs_drum_selected==7);
        in.pressed=FW_BIT(FW_BTN_OCT_DOWN);app_frame(&in);in.pressed=0;
        shown_page=-1;draw_page();host_write_ppm("build/host/drum-mixer.ppm");
        project_slot=64;DCHECK(project_save());
        project_slot=rs_category_slot(0);DCHECK(project_load_slot());
        for(unsigned i=0;i<8;i++)DCHECK(le_drum_part[i]==100);
        project_slot=64;DCHECK(project_load_slot());
        for(unsigned i=0;i<8;i++)DCHECK(le_drum_part[i]==((99-i)|(i==7?128u:0u)));
        // Kit changes do not erase mixer settings; a legacy/factory recall does.
        project_slot=rs_category_slot(1);DCHECK(project_load_slot());
        for(unsigned i=0;i<8;i++)DCHECK(le_drum_part[i]==100);
        puts("STAGE14H PASS all eight selections/levels/mute/unmute, unchanged octave, storage roundtrip, factory defaults");
        #undef DCHECK
    }
    if(str_eq(cmd,"stage14hdrum")){
        unsigned lane=(unsigned)atoi(a),level=(unsigned)atoi(b),kit=(unsigned)atoi(c);
        if(lane>=8||level>256||kit>2)abort();
        ls_param[LS_PLAY]=0;le_sky_enabled=0;
        le_master_mix=le_master_amount=le_drum_send=0;
        le_drum_volume=1000;le_drum_kit=kit;
        le_param[LP_RES_OUT]=0;le_r2_set(LE_R2_VOLUME,0);le_mfx_set(0,0);
        for(unsigned j=0;j<8;j++)le_drum_part[j]=100;
        le_drum_part[lane]=(uint8_t)(level==256?100:level);
        host_frames(60);
        if(level!=256)le_drum_hit(lane,110);
    }
'''
try:import stage14g_keyboard_synth as previous
except ModuleNotFoundError:previous=None
if previous:HOST=previous.HOST+TEST
