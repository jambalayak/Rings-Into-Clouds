/* Living Sky: two 240x120 strips in the existing shared canvas.
 * Pure display work, driven by actual Resonator/drum events, Sky state and
 * existing wet-level telemetry. No audio or project changes. */
static uint8_t living_drum_seen[8],living_drum_glow[8];
static uint16_t living_sky_phase;
static void living_line(int strip,int x0,int y0,int x1,int y1,uint16_t c)
{
    const int lo=strip,hi=strip+119;
    if((y0<lo&&y1<lo)||(y0>hi&&y1>hi))return;
    if(y0<lo||y0>hi){int y=y0<lo?lo:hi;x0+=(x1-x0)*(y-y0)/(y1-y0);y0=y;}
    if(y1<lo||y1>hi){int y=y1<lo?lo:hi;x1+=(x0-x1)*(y-y1)/(y0-y1);y1=y;}
    cv_line(x0,y0-strip,x1,y1-strip,c);
}
static void living_ellipse(int strip,int cx,int cy,int rx,int ry,uint16_t c)
{
    int px=cx+rx,py=cy;
    for(int i=2;i<=64;i+=2){
        int x=cx+rs_sin(i+16)*rx/64,y=cy+rs_sin(i)*ry/64;
        living_line(strip,px,py,x,y,c);px=x;py=y;
    }
}
static void living_background(int strip)
{
    if(!le_sky_enabled)return;
    int t=living_sky_phase&63;
    int mode=le_param[LP_LOC_MODE];
    uint16_t jade=rs_tint(RS_PANEL_JADE,24),lilac=rs_tint(RS_PANEL_LILAC,24);
    if(mode==0){
        for(int j=0;j<80;j++){
            int x=5+(j*71+t*(1+j%3))%230,y=6+(j*53+t/2+j%7)%228;
            living_line(strip,x,y,x+2+(j%3),y,j&1?jade:lilac);
        }
    }else if(mode==1){
        for(int j=0;j<9;j++){
            int px=8,py=30+j*22;
            for(int a=1;a<=24;a++){
                int x=8+a*224/24,y=30+j*22+rs_sin(a*4+t+j*5)*12/64;
                living_line(strip,px,py,x,y,j&1?jade:lilac);px=x;py=y;
            }
        }
    }else if(mode==2){
        for(int j=1;j<=7;j++){
            int rx=12+j*13,ry=18+j*11;
            living_ellipse(strip,120,120,rx,ry,j&1?jade:lilac);
            int a=t-j*7,x=120+rs_sin(a+16)*rx/64,y=120+rs_sin(a)*ry/64;
            living_line(strip,x-2,y,x+2,y,RS_PANEL_LILAC);
        }
    }else{
        for(int j=0;j<36;j++){
            int x=12+j*6,h=8+(rs_sin(j*11+t)+64)*(rs_sin(j*32/36)+64)/220;
            living_line(strip,x,120-h,x,120+h,j&1?jade:lilac);
        }
    }
}
static void living_resonator(int strip,unsigned age)
{
    int e=age<600u?(int)(600u-age)*11/600:0,t=(int)((fm1_ms/12u)&63u);
    int model=le_param[LP_RES_MODEL],structure=le_param[LP_RES_STRUCT];
    if(model==0){
        for(int j=1;j<=8;j++){
            int px=0,py=0;
            for(int a=0;a<=64;a+=2){
                int r=82*j/8+e*rs_sin(a*5+t+j*5)/96;
                int x=120+rs_sin(a+16)*r/64,y=120+rs_sin(a)*r*48/(64*82);
                if(a)living_line(strip,px,py,x,y,rs_tint(RS_PANEL_JADE,j==8?90:54+j*4));
                px=x;py=y;
            }
        }
        int sx,sy;
        rs_mallet_pose(rs_res_struck?(int)rs_res_strike_pos:le_param[LP_RES_POS],age,rs_res_struck,&sx,&sy);
        if(e)living_ellipse(strip,sx,120,4+(11-e)*3,3+(11-e),rs_tint(RS_PANEL_CHAMP,20+e*7));
        living_line(strip,120,74,sx,69+sy,RS_PANEL_CHAMP);
        living_line(strip,sx-2,69+sy,sx+2,69+sy,RS_PANEL_CHAMP);
    }else if(model==1||model==2){
        for(int j=0;j<7;j++){
            int cy=70+j*16,px=27,py=cy;
            for(int a=1;a<=24;a++){
                int x=27+a*186/24,y=cy+e*rs_sin(a*(model==1?5:3+j)+t+j*7)*rs_sin(a*32/24)/4096;
                living_line(strip,px,py,x,y,rs_tint(model==1?RS_PANEL_JADE:RS_PANEL_LILAC,55+j*5));px=x;py=y;
            }
        }
    }else if(model==3){
        for(int j=0;j<6;j++){
            int px=0,py=0;
            for(int a=0;a<=64;a++){
                int x=120+rs_sin(a*3+j*3+(e?t:0))*(55+j*4+e)/64;
                int y=120+rs_sin(a*2+j*5+structure/80)*(30+j*4+e/2)/64;
                if(a)living_line(strip,px,py,x,y,rs_tint(j&1?RS_PANEL_LILAC:RS_PANEL_JADE,42+j*9));
                px=x;py=y;
            }
        }
    }else{
        for(int j=0;j<7;j++){
            int x=30+j*30,y=112+(j*13+structure/100)%32,sway=e*rs_sin(t+j*8)/64;
            living_line(strip,x,62,x+sway,y-12,rs_tint(RS_PANEL_LILAC,68));
            living_ellipse(strip,x+sway,y,6,13,RS_PANEL_JADE);
            if(e)living_ellipse(strip,x+sway,y,9+e/3,17,rs_tint(RS_PANEL_JADE,35));
        }
    }
}
static void draw_living_sky(void)
{
    rs_resonator_observe();
    if(shown_page==P_VIS&&frame_n%3u!=0u)return;
    if(!le_param[LP_LOC_FREEZE])living_sky_phase=(uint16_t)(fm1_ms/32u);
    for(int j=0;j<8;j++){
        uint8_t n=le_visual_drum_hit[j];
        if(shown_page!=P_VIS){living_drum_seen[j]=n;living_drum_glow[j]=0;}
        if(n!=living_drum_seen[j]){living_drum_seen[j]=n;living_drum_glow[j]=8;}
        else if(living_drum_glow[j])--living_drum_glow[j];
    }
    unsigned age=rs_res_age();
    for(int strip=0;strip<240;strip+=120){
        cv_begin(240,120,C_BG);
        living_background(strip);
        if(le_master_enabled&&le_rev_diag[RD_WET]){
            unsigned level=le_rev_diag[RD_WET]/400u;if(level>40u)level=40;
            for(int j=0;j<3;j++)living_ellipse(strip,120,120,91+j*8,74+j*12,rs_tint(RS_PANEL_LILAC,12+level));
        }
        living_resonator(strip,age);
        for(int j=0;j<8;j++)if(living_drum_glow[j]){
            int x=j<4?18:222,y=35+(j%4)*55,r=12-living_drum_glow[j];
            living_ellipse(strip,x,y,r,r,rs_tint(RS_PANEL_CHAMP,20+living_drum_glow[j]*9));
        }
        cv_blit(0,(unsigned)strip);
        le_prepare();
    }
}
