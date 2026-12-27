/* Handbook geometry, integer-only; one shared 240x96 tile. */
static const int8_t rs_wave[64]={0,6,12,19,24,30,36,41,45,49,53,56,59,61,63,64,64,64,63,61,59,56,53,49,45,41,36,30,24,19,12,6,0,-6,-12,-19,-24,-30,-36,-41,-45,-49,-53,-56,-59,-61,-63,-64,-64,-64,-63,-61,-59,-56,-53,-49,-45,-41,-36,-30,-24,-19,-12,-6};
static int rs_sin(int a){return rs_wave[(unsigned)a&63u];}
static uint16_t rs_tint(uint16_t c,unsigned k){
    unsigned r=((c>>11)*k+(C_BG>>11)*(100-k))/100;
    unsigned g=(((c>>5)&63)*k+((C_BG>>5)&63)*(100-k))/100;
    unsigned b=((c&31)*k+(C_BG&31)*(100-k))/100;
    return (uint16_t)((r<<11)|(g<<5)|b);
}
static void rs_ellipse(int cx,int cy,int rx,int ry,uint16_t c){
    int px=cx+rx,py=cy;
    for(int i=2;i<=64;i+=2){
        int x=cx+rs_sin(i+16)*rx/64,y=cy+rs_sin(i)*ry/64;
        cv_line(px,py,x,y,c);px=x;py=y;
    }
}
static void rs_membrane(int cx,int cy,int rx,int ry,uint16_t c){
    int x=rx;
    for(int y=0;y<=ry;y++){
        while(x>0&&x*x*ry*ry+y*y*rx*rx>rx*rx*ry*ry)--x;
        cv_rect(cx-x,cy+y,2*x+1,1,c);
        if(y)cv_rect(cx-x,cy-y,2*x+1,1,c);
    }
}
/* Observe actual worker hits independent of redraw or bank/page changes.
 * A completed recoil retains its final pose until another strike. */
static uint8_t rs_res_seen,rs_res_struck,rs_res_active;
static uint16_t rs_res_strike_pos;
static uint32_t rs_res_strike_ms;
static void rs_resonator_observe(void){
    uint8_t hit=le_visual_res_hit;
    if(hit!=rs_res_seen){
        rs_res_seen=hit;rs_res_struck=rs_res_active=1;
        rs_res_strike_ms=fm1_ms;rs_res_strike_pos=le_visual_res_position;
    }
    if(rs_res_active&&fm1_ms-rs_res_strike_ms>=600u)rs_res_active=0;
}
static unsigned rs_res_age(void){
    return rs_res_active?fm1_ms-rs_res_strike_ms:600u;
}
static void rs_mallet_pose(int pos,unsigned age,unsigned struck,int* x,int* y){
    if(pos<0)pos=0;
    if(pos>1000)pos=1000;
    *x=55+pos*130/1000;
    if(!struck){*y=25;return;}
    /* Contact at y=51, ease out into the final recoil at y=35.
     * The same clamped formula is used during and after playback. */
    int q=age<300u?(int)age:300;
    *y=51-(16*(600*q-q*q))/90000;
}
static void draw_resonator(void){
    rs_resonator_observe();
    unsigned age=rs_res_age();
    int e=age<600u?(int)(600u-age)*10/600:0;
    int pos=le_param[LP_RES_POS],structure=le_param[LP_RES_STRUCT],model=le_param[LP_RES_MODEL];
    int t=(int)((fm1_ms/12u)&63u);
    cv_begin(240,VIS_H,C_BG);
    if(model==0){
        rs_membrane(120,51,87,36,rs_tint(RS_PANEL_JADE,20));
        for(int j=1;j<=8;j++){
            int px=0,py=0;
            for(int a=0;a<=64;a+=2){
                int r=87*j/8+e*rs_sin(a*5+t+j*5)/96;
                int x=120+rs_sin(a+16)*r/64,y=51+rs_sin(a)*r*36/(64*87);
                if(a)cv_line(px,py,x,y,rs_tint(RS_PANEL_JADE,j==8?85:44+j*4));
                px=x;py=y;
            }
        }
        int sx,sy;
        rs_mallet_pose(rs_res_struck?(int)rs_res_strike_pos:pos,age,rs_res_struck,&sx,&sy);
        if(e)rs_ellipse(sx,51,3+(10-e)*3,2+(10-e),rs_tint(RS_PANEL_CHAMP,20+e*7));
        cv_line(120,5,sx,sy,RS_PANEL_CHAMP);
        rs_disk(sx,sy,2,RS_PANEL_CHAMP);
    }else if(model==1||model==2){
        for(int j=0;j<7;j++){
            int cy=14+j*11,px=25,py=cy;
            uint16_t c=rs_tint(model==1?RS_PANEL_JADE:RS_PANEL_LILAC,j==3?90:50+j*4);
            for(int a=1;a<=24;a++){
                int x=25+a*190/24;
                int y=cy+e*rs_sin(a*(model==1?5:3+j)+t+j*7)*rs_sin(a*32/24)/(64*64);
                cv_line(px,py,x,y,c);px=x;py=y;
            }
        }
    }else if(model==3){
        for(int j=0;j<6;j++){
            int px=0,py=0;
            uint16_t c=rs_tint(j&1?RS_PANEL_LILAC:RS_PANEL_JADE,38+j*10);
            for(int a=0;a<=64;a++){
                int x=120+rs_sin(a*3+j*3+(e?t:0))*(55+j*4+e)/64;
                int y=48+rs_sin(a*2+j*5+structure/80)*(18+j*3+e/2)/64;
                if(a)cv_line(px,py,x,y,c);
                px=x;py=y;
            }
        }
    }else{
        for(int j=0;j<7;j++){
            int x=24+j*32,cy=31+(j*13+structure/100)%30;
            int sway=e*rs_sin(t+j*8)/64;
            cv_line(x,7,x+sway,cy-8,rs_tint(RS_PANEL_LILAC,62));
            rs_ellipse(x+sway,cy,5,9,rs_tint(j==pos*6/1000?RS_PANEL_CHAMP:RS_PANEL_JADE,65+e*3));
            if(e)rs_ellipse(x+sway,cy,8+e/3,13,rs_tint(RS_PANEL_JADE,30));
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


