/* Real transport counters and worker hit markers, never UI-generated notes. */
static void draw_rs_orbiter(void){
    static uint8_t seen[3];
    static uint16_t pulse_ms[3];
    const uint32_t counts[3]={orb_view.t1,orb_view.t2,orb_view.t3};
    const uint16_t now=(uint16_t)fm1_ms;
    cv_begin(240,VIS_H,C_BG);
    for(int j=0;j<3;j++){
        uint8_t n=(uint8_t)counts[j];
        if(shown_page!=page){seen[j]=n;pulse_ms[j]=now-1000u;}
        if(n!=seen[j]){seen[j]=n;pulse_ms[j]=now;}
        int rx=26+j*19,ry=12+j*9,a=orb_view.x[j]/2;
        uint16_t c=j==0?RS_PANEL_JADE:j==1?RS_PANEL_LILAC:RS_PANEL_CHAMP;
        rs_ellipse(120,36,rx,ry,rs_tint(c,36+orb_view.x[3]/4));
        int x=120+rs_sin(a+16)*rx/64,y=36+rs_sin(a)*ry/64;
        rs_disk(x,y,5,rs_tint(c,48));rs_disk(x-1,y-1,3,c);
        if((uint16_t)(now-pulse_ms[j])<160u){rs_ellipse(x,y,8,7,c);}
        else pulse_ms[j]=now-1000u;
        char v[12];fmt_int(v,(int32_t)(counts[j]%10000u));
        cv_text(j*80+4,77,&FONT_S,j==0?"T1":j==1?"T2":"T3",c);
        cv_text(j*80+25,77,&FONT_S,v,C_WHITE);
    }
    cv_rect(5,36,2,2,rs_tint(RS_PANEL_LILAC,30+orb_view.x[3]/2));
    cv_rect(233,26,2,2,rs_tint(RS_PANEL_LILAC,30+orb_view.x[3]/2));
    cv_blit(0,VIS_Y);
}
static void draw_rs_drums(void){
    static uint8_t seen[8];
    static uint16_t time[8];
    const uint16_t now=(uint16_t)fm1_ms;
    static const char *const names[]={"KICK","SNARE","CLAP","HH CL","HH OP","TOM","RIM","BELL"};
    cv_begin(240,VIS_H,C_BG);
    for(int j=0;j<8;j++){
        uint8_t n=le_visual_drum_hit[j];
        if(shown_page!=page){seen[j]=n;time[j]=now-1000u;}
        if(n!=seen[j]){seen[j]=n;time[j]=now;}
        unsigned age=(uint16_t)(now-time[j]);
        if(age>=360u)time[j]=now-1000u;
        int e=age<360u?(int)(360u-age)*9/360:0;
        int x=30+(j%4)*60,y=15+(j/4)*47;
        uint16_t c=rs_tint(j&1?RS_PANEL_CHAMP:RS_PANEL_JADE,60+e*4);
        if(j==0){for(int k=1;k<=3;k++)rs_ellipse(x,y,k*5+e/2,k*3,c);}
        else if(j==1){for(int k=-3;k<=3;k++){int py=y+k*3;for(int a=0;a<8;a++)cv_line(x-20+a*5,py+rs_sin(a*12+k*6)*e/128,x-15+a*5,py+rs_sin((a+1)*12+k*6)*e/128,c);}}
        else if(j==2){rs_ellipse(x-10-e/2,y,7,11,c);rs_ellipse(x+10+e/2,y,7,11,c);}
        else if(j==3||j==4){rs_ellipse(x,y-2-e/2,19,4,c);rs_ellipse(x,y+2+(j==4?5:0)+e/3,19,4,c);}
        else if(j==5){rs_ellipse(x,y-5,13,4,c);cv_line(x-13,y-5,x-9,y+9,c);cv_line(x+13,y-5,x+9,y+9,c);rs_ellipse(x,y+9,9,3,c);}
        else if(j==6){rs_ellipse(x,y,16,12,c);rs_ellipse(x,y,11,8,c);}
        else {for(int k=0;k<5;k++){int a=k*13;rs_disk(x+rs_sin(a+16)*(9+e)/64,y+rs_sin(a)*(6+e/2)/64,2,c);}rs_ellipse(x,y,18,13,rs_tint(c,45));}
        rs_fit(x-26,y+17,56,names[j],e?RS_PANEL_CHAMP:C_GRAY);
    }
    cv_blit(0,VIS_Y);
}
static void draw_rs_reverb(void){
    cv_begin(240,VIS_H,C_BG);
    uint32_t wet=le_rev_diag[RD_WET];int e=wet>16000u?16:(int)(wet/1000u);
    if(!le_master_enabled)e=0;
    uint16_t jade=rs_tint(RS_PANEL_JADE,le_master_enabled?45+e*3:23);
    uint16_t lilac=rs_tint(RS_PANEL_LILAC,le_master_enabled?45+e*3:23);
    for(int j=0;j<5;j++){
        rs_ellipse(120,39,78-j*9,9+j*5,j&1?jade:lilac);
        rs_ellipse(120,39,12+j*8,33-j*3,j&1?lilac:jade);
    }
    if(e)rs_ellipse(120,39,80+e/2,34,rs_tint(RS_PANEL_JADE,30+e*3));
    cv_text(6,77,&FONT_S,le_master_enabled?"CHAMBER":"BYPASS",C_GRAY);
    cv_rect(101,82,60,3,C_LINE);
    int a=le_master_amount*60/1000,b=le_drum_send*60/1000;
    if(a>0)cv_rect(101,82,a,3,RS_PANEL_JADE);
    cv_rect(174,82,60,3,C_LINE);if(b>0)cv_rect(174,82,b,3,RS_PANEL_CHAMP);
    cv_blit(0,VIS_Y);
}
static int rs_lfo_shape(unsigned wave,unsigned a){
    a&=63u;
    switch(wave){case 0:return rs_sin((int)a);case 1:return a<16u?(int)a*4:a<48u?128-(int)a*4:(int)a*4-256;
    case 2:return (int)a*2-64;case 3:return a<32u?64:-64;default:return (int)(((a/8u)*37u+19u)%113u)-56;}
}
static void draw_rs_mod(void){
    cv_begin(240,VIS_H,C_BG);
    if(page==P_ENV||page==P_ENV_CFG){
        unsigned total=(unsigned)mod_ui.attack+mod_ui.decay+mod_ui.release+3u;
        int ax=12+((unsigned)mod_ui.attack+1u)*152u/total;
        int dx=ax+((unsigned)mod_ui.decay+1u)*152u/total;
        int sx=dx+48,sy=70-(int)((uint32_t)mod_ui.sustain*57u/65535u);
        cv_line(12,70,ax,13,RS_PANEL_JADE);cv_line(ax,13,dx,sy,RS_PANEL_JADE);
        cv_line(dx,sy,sx,sy,RS_PANEL_LILAC);cv_line(sx,sy,212,70,RS_PANEL_JADE);
        rs_disk(ax,13,2,RS_PANEL_JADE);rs_disk(dx,sy,2,RS_PANEL_LILAC);
        cv_text(8,77,&FONT_S,N_ENV_INPUT[mod_ui.env_source],C_GRAY);
        cv_text(88,77,&FONT_S,N_ENV_MODE[mod_ui.env_mode],C_GRAY);
        if(le_visual_cv_active){int y=70-le_visual_cv[4]*57/32767;rs_disk(226,y,3,RS_PANEL_CHAMP);}
    }else if(page==P_PATCH){
        cv_text(8,8,&FONT_S,N_PATCH_SRC[mod_src],RS_PANEL_JADE);
        rs_fit(136,8,98,mod_module?mod_sky_dest[mod_dest]:mod_res_dest[mod_dest],RS_PANEL_LILAC);
        rs_ellipse(28,39,5,5,RS_PANEL_JADE);rs_ellipse(203,39,5,5,RS_PANEL_LILAC);
        if(mod_route_amount()){int px=33,py=39;for(int i=1;i<=24;i++){int x=33+i*165/24,y=39+rs_sin(i*32/24)*25/64;cv_line(px,py,x,y,RS_PANEL_CHAMP);px=x;py=y;}}
        cv_text(8,77,&FONT_S,mod_full?"ROUTES FULL":mod_route_amount()?"EDIT: REMOVE":"NO CONNECTION",C_GRAY);
    }else{
        unsigned selected=mod_lfo_index();
        for(unsigned j=0;j<4;j++){
            int y=11+(int)j*23,px=50,py=y;
            uint16_t c=rs_tint(j==selected?RS_PANEL_JADE:RS_PANEL_LILAC,j==selected?100:55);
            char lab[5]={'L','F','O',(char)('1'+j),0};cv_text(1,y-8,&FONT_S,lab,c);
            cv_line(49,y,219,y,C_LINE);
            int depth=mod_ui.lfo[j].depth*9/32767;
            unsigned off=mod_ui.lfo[j].offset>>26;
            for(int a=0;a<=64;a++){
                int x=50+a*168/64,v=rs_lfo_shape(mod_ui.lfo[j].waveform,a+off);
                if(mod_ui.lfo[j].unipolar&1u)v=(v+64)/2;
                int yy=y-v*depth/64;if(a)cv_line(px,py,x,yy,c);px=x;py=yy;
            }
            if(le_visual_cv_active){int yy=y-le_visual_cv[j]*9/32767;rs_disk(229,yy,2,RS_PANEL_CHAMP);}
        }
    }
    cv_blit(0,VIS_Y);
}
