/* Sky: original instrument styling, three large / four smaller fixed knobs.
 * No scope, waveform or extra buffer. Blend auxiliaries remain visible below.
 * Attenuate actual RGB565 values towards the background at 45% opacity. */
static uint16_t sky_ink(uint16_t c,unsigned active)
{
    if(active)return c;
    const unsigned bg=C_BG;
    unsigned r=(((c>>11)&31u)*45u+((bg>>11)&31u)*55u+50u)/100u;
    unsigned g=(((c>>5)&63u)*45u+((bg>>5)&63u)*55u+50u)/100u;
    unsigned b=((c&31u)*45u+(bg&31u)*55u+50u)/100u;
    return (uint16_t)((r<<11)|(g<<5)|b);
}
static void sky_dial(int cx,int cy,int r,int32_t v,const prm_t* p,unsigned active)
{
    unsigned pos=p->hi>p->lo?(unsigned)((v<p->lo?0:v>p->hi?p->hi-p->lo:v-p->lo)*256/(p->hi-p->lo)):0;
    for(unsigned i=0;i<17;i++){
        int x=rs_dial_xy[i][0],y=rs_dial_xy[i][1];
        cv_line(cx+x*(r+2)/64,cy+y*(r+2)/64,cx+x*(r+4)/64,cy+y*(r+4)/64,
            sky_ink(i*16<=pos?RS_PANEL_LILAC:C_LINE,active));
    }
    rs_disk(cx,cy+1,r,sky_ink(RS_PANEL_SHADE,active));
    rs_disk(cx,cy,r-1,sky_ink(RS_PANEL_EDGE,active));
    rs_disk(cx,cy,r-3,sky_ink(RS_PANEL_CAP,active));
    unsigned i=pos>>4,frac=pos&15;
    int x=rs_dial_xy[i][0],y=rs_dial_xy[i][1];
    if(i<16){x+=(rs_dial_xy[i+1][0]-x)*(int)frac/16;y+=(rs_dial_xy[i+1][1]-y)*(int)frac/16;}
    cv_line(cx+x*3/64,cy+y*3/64,cx+x*(r-4)/64,cy+y*(r-4)/64,sky_ink(C_WHITE,active));
}
static void sky_tile(int slot,int id,int32_t v)
{
    static const char* const names[]={"POSITION","SIZE","PITCH","IN GAIN","DENSITY","TEXTURE","BLEND","SPREAD","FEEDBACK","MODE","QUALITY"};
    unsigned k=panel_slot_key(page,panel_bank,slot);
    unsigned active=k||panel_dedicated_slot(page,slot);
    int x,y,w,h;
    if(slot<3){x=slot*80;y=54;w=80;h=73;}
    else if(slot<7){x=(slot-3)*60;y=127;w=60;h=65;}
    else if(slot<9){x=(slot-7)*120;y=192;w=120;h=27;}
    else{x=(slot-9)*120;y=24;w=120;h=30;}
    char value[20];prm_text(value,id,v);
    cv_begin((unsigned)w,(unsigned)h,C_BG);
    uint16_t label=sky_ink(C_HI,active),val=sky_ink(C_WHITE,active);
    if(slot<7){
        /* A 6px encoder badge sits by the dial, not over its label. */
        rs_fit(1,1,w-2,names[slot],label);
        sky_dial(w/2,slot<3?34:30,slot<3?17:12,v,&PRM[id],k);
        rs_fit(1,h-16,w-2,value,val);
        if(k)rs_knob_number(2,25,k,RS_PANEL_LILAC);
    }else{
        rs_fit(12,0,w-12,slot==9?"ALGO: MODE":names[slot],label);
        rs_fit(12,h-16,w-12,value,val);
        if(k)rs_knob_number(2,7,k,RS_PANEL_LILAC);
    }
    cv_blit((unsigned)x,(unsigned)y);
}
static void draw_sky_panel(void)
{
    /* Cache only 11 small native parameter values. Updated on bank/page change,
     * not every display tick, and yield to the existing audio worker per tile. */
    static int16_t values[11];
    static uint8_t flags;
    int force=shown_page!=page;
    if(force){
        lcd_fill(0,0,240,240,C_BG);
        cv_begin(240,24,C_BG);
        cv_text(6,4,&FONT_S,"SKY",C_WHITE);
        const char* name=panel_bank_name();
        cv_text(234-text_w(&FONT_S,name),4,&FONT_S,name,RS_PANEL_LILAC);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    }
    for(int slot=0;slot<11;slot++){
        int id=panel_param(page,slot);int32_t v=prm_get(id);
        if(force||values[slot]!=v){sky_tile(slot,id,v);values[slot]=(int16_t)v;le_prepare();}
    }
    unsigned current=(le_param[LP_LOC_FREEZE]?1u:0u)|(le_sky_enabled?2u:0u);
    if(force||flags!=current){
        flags=(uint8_t)current;
        cv_begin(240,21,C_BG);
        cv_rect(0,0,240,1,C_LINE);
        cv_text(4,3,&FONT_S,flags&1?"EDIT: FROZEN":"EDIT: LIVE",flags&1?RS_PANEL_CHAMP:C_GRAY);
        const char* state=flags&2?"PRESET: ON":"PRESET: BYPASS";
        cv_text(236-text_w(&FONT_S,state),3,&FONT_S,state,flags&2?RS_PANEL_LILAC:C_GRAY);
        cv_blit(0,219);le_prepare();
    }
}
