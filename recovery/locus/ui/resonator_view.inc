/* Read existing final-output scope only. No DSP writes, extra audio buffers
 * or synthetic excitation events. Motion is a mix-energy proxy, not per-voice telemetry. */
static int rs_abs_scope(int16_t v){return v<0?-(int)v:(int)v;}
static void rs_ellipse(int cx,int cy,int rx,int ry,uint16_t c)
{
    int px=cx,py=cy+ry;
    for(unsigned i=0;i<17;i++){
        int x=cx+rs_dial_xy[i][0]*rx/64;
        int y=cy+rs_dial_xy[i][1]*ry/64;
        cv_line(px,py,x,y,c);px=x;py=y;
    }
    cv_line(px,py,cx,cy+ry,c);
}
static void draw_resonator(void)
{
    int16_t sc[32];
    ab_scope_read(sc,32);
    int peak=0;
    for(unsigned i=0;i<32;i++)if(rs_abs_scope(sc[i])>peak)peak=rs_abs_scope(sc[i]);
    int energy=peak*14/32768,structure=le_param[LP_RES_STRUCT],position=le_param[LP_RES_POS];
    int model=le_param[LP_RES_MODEL];
    cv_begin(240,VIS_H,C_BG);
    uint16_t shade=energy?RS_PANEL_EDGE:C_LINE;
    if(model==0){
        for(int r=1;r<=4;r++)rs_ellipse(120,49,15*r+energy,7*r+energy/2,r==4?RS_PANEL_JADE:shade);
        if(energy>1){
            int strike=68+position*104/1000;
            cv_line(120,3,strike,49-energy,RS_PANEL_CHAMP);
            cv_rect(strike-2,47-energy,5,3,RS_PANEL_CHAMP);
        }
    }else if(model==1||model==2){
        for(int lane=0;lane<7;lane++){
            int x0=model==1?24:24+lane*5, x1=model==1?216:216-lane*8;
            int y0=13+lane*11,px=x0,py=y0;
            for(int j=1;j<=12;j++){
                int x=x0+(x1-x0)*j/12;
                int wave=sc[(j*2+lane*3)&31]*(model==1?8:13)/32768;
                int y=y0+((j==12)?0:wave);
                cv_line(px,py,x,y,lane==3?RS_PANEL_JADE:shade);px=x;py=y;
            }
        }
    }else if(model==3){
        int px=120,py=48;
        for(int i=0;i<32;i++){
            int x=120+sc[i]*84/32768;
            int y=48+sc[(i+5+structure/125)&31]*36/32768;
            cv_line(px,py,x,y,i&1?RS_PANEL_LILAC:RS_PANEL_JADE);px=x;py=y;
        }
        if(!energy){rs_ellipse(120,48,42,17,C_LINE);rs_ellipse(120,48,17,32,C_LINE);}
    }else{
        int px=20,py=48;
        for(int i=0;i<7;i++){
            int x=20+i*33, y=48+((i*17+structure/65)%39)-19+sc[(i*4)&31]*energy/32768;
            cv_line(px,py,x,y,shade);
            rs_disk(x,y,2+(i==position*6/1000),RS_PANEL_JADE);px=x;py=y;
        }
    }
    cv_blit(0,VIS_Y);
}
static void draw_home(void)
{
    char value[16];
    if(shown_page!=P_HOME){
        cv_begin(240,24,C_BG);
        cv_text(6,4,&FONT_S,"OVERVIEW",C_WHITE);
        cv_text(234-text_w(&FONT_S,"HOME: RES"),4,&FONT_S,"HOME: RES",C_HI);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    }
    cv_begin(240,120,C_BG);
    for(int track=0;track<2;track++){
        int y=track*60;
        uint16_t c=track==home_track?RS_PANEL_JADE:C_GRAY;
        if(track==home_track)cv_rect(0,y+6,3,48,RS_PANEL_JADE);
        cv_text(10,y+4,&FONT_S,track?"2 DRUMS":"1 RESONATOR",c);
        cv_text(10,y+25,&FONT_S,track?N_DRUM_KIT[le_drum_kit]:N_MODEL[le_param[LP_RES_MODEL]],C_WHITE);
        if(track)cv_text(136,y+25,&FONT_S,"LEVEL",C_GRAY);
        else cv_text(136,y+25,&FONT_S,"SKY",C_GRAY);
        if(track){fmt_int(value,le_drum_volume/10);cv_text(200,y+25,&FONT_S,value,C_WHITE);}
        else cv_text(176,y+25,&FONT_S,le_sky_enabled?"ON":"OFF",C_WHITE);
        cv_rect(0,y+59,240,1,C_LINE);
    }
    cv_blit(0,24);
    le_prepare();
    cv_begin(240,VIS_H,C_BG);
    cv_text(10,4,&FONT_S,"ALGO: TRACK",C_GRAY);
    cv_text(10,24,&FONT_S,"EDIT: OPEN",RS_PANEL_JADE);
    cv_text(10,52,&FONT_S,"FX  SEQ  LFO  ENV  ARP",C_GRAY);
    fmt_int(value,ls_param[LS_BPM]);cv_text(10,76,&FONT_S,value,C_WHITE);
    cv_text(42,76,&FONT_S,"BPM",C_GRAY);
    cv_text(136,76,&FONT_S,ls_param[LS_PLAY]?"PLAYING":"STOPPED",ls_param[LS_PLAY]?RS_PANEL_JADE:C_GRAY);
    cv_blit(0,VIS_Y);
}
