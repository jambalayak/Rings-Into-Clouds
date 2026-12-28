/* Marbles hardware control geometry adapted to the FM-1 square screen.
 * Rate/Spread are the two large dials; the other six are equal smaller dials.
 * Keep the asymmetric stagger of the left/right bias and jitter/steps.
 * No animation and no additional framebuffer or per-panel mutable storage. */
static const uint8_t orb_tiles[8][5]={
    /* x, y, width, height, radius */
    {90,24,60,54,13},   /* Deja Vu */
    {28,48,62,64,18},   /* Rate */
    {150,48,62,64,18},  /* Spread */
    {90,78,60,58,13},   /* Length */
    {0,112,54,56,13},   /* t Bias */
    {186,112,54,56,13}, /* X Bias */
    {54,136,66,56,13},  /* Jitter */
    {120,136,66,56,13}  /* Steps */
};
static const char* const orb_names[]={
    "DEJA VU","RATE","SPREAD","LENGTH","T BIAS","X BIAS","JITTER","STEPS",
    "STRUM","PITCH","DRUM","MOD","BPM","TRANS"
};
static void orb_tile(int slot,int id,int32_t v)
{
    const unsigned key=panel_slot_key(page,panel_bank,slot);
    const uint16_t label=sky_ink(C_HI,key),accent=slot==0||slot==3?RS_PANEL_CHAMP:slot==2||slot==5||slot==7?RS_PANEL_LILAC:RS_PANEL_JADE;
    int x,y,w,h;
    if(slot<8){
        x=orb_tiles[slot][0];y=orb_tiles[slot][1];w=orb_tiles[slot][2];h=orb_tiles[slot][3];
        int r=orb_tiles[slot][4];
        cv_begin(w,h,C_BG);
        sky_dial(w/2,r+4,r,v,&PRM[id],key);
        rs_fit(0,h-16,w,orb_names[slot],label);
        if(key)rs_knob_number(1,1,key,accent);
    }else{
        x=(slot-8)%3*80;y=192+(slot-8)/3*24;w=80;h=24;
        cv_begin(w,h,C_BG);
        cv_rect(0,0,w,1,C_LINE);
        char value[20],line[20];prm_text(value,id,v);
        /* The actual value and short label share a row. */
        str_cpy(line,orb_names[slot],sizeof line);
        unsigned n=str_len(line);line[n++]=' ';line[n]=0;
        for(unsigned j=0;value[j]&&n+1<sizeof line;j++)line[n++]=value[j];
        line[n]=0;
        rs_fit(8,4,w-8,line,label);
        if(key)rs_knob_number(1,6,key,accent);
    }
    cv_blit(x,y);
}
static void draw_orbiter_panel(void)
{
    int force=shown_page!=page,changed=force;
    if(force)lcd_fill(0,0,240,240,C_BG);
    for(int slot=0;slot<14;slot++){
        int id=panel_param(page,slot);int32_t v=prm_get(id);
        if(force||panel_values[slot]!=v){
            orb_tile(slot,id,v);panel_values[slot]=(int16_t)v;le_prepare();changed=1;
        }
    }
    if(changed){
        cv_begin(240,24,C_BG);
        cv_text(4,4,&FONT_S,"ORBITER",C_WHITE);
        const char* bank=panel_bank_name();
        cv_text(236-text_w(&FONT_S,bank),4,&FONT_S,bank,RS_PANEL_LILAC);
        /* Dial pointers are always visible. Numerical value of last edited
         * knob is shown here without sacrificing the physical layout. */
        if(touched>=0&&touched<8&&panel_slot_key(page,panel_bank,touched)){
            char v[20];prm_text(v,panel_param(page,touched),panel_values[touched]);
            rs_fit(68,4,92,v,RS_PANEL_CHAMP);
        }
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    }
}
