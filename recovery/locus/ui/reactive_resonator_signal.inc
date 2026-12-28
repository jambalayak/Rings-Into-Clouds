/* Stage 10F: shared signal-driven geometry for Home and Living Sky. */
static void living_line(int strip,int x0,int y0,int x1,int y1,uint16_t c);
static void living_ellipse(int strip,int cx,int cy,int rx,int ry,uint16_t c);

static int rs_v_bound(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static int rs_v_abs(int v){return v<0?-v:v;}
static int rs_v_y(int y){return 54+y*132/96;}
static void rs_v_line(int strip,int x0,int y0,int x1,int y1,uint16_t c){
    if(strip<0)cv_line(x0,y0,x1,y1,c);
    else living_line(strip,x0,rs_v_y(y0),x1,rs_v_y(y1),c);
}
static void rs_v_ellipse(int strip,int x,int y,int rx,int ry,uint16_t c){
    if(strip<0)rs_ellipse(x,y,rx,ry,c);
    else living_ellipse(strip,x,rs_v_y(y),rx,ry*132/96,c);
}
static uint16_t rs_v_ink(uint16_t c,int level,int bright){
    return rs_tint(c,(unsigned)(level*(35+bright*65/1000)/100));
}
static int rs_v_focus(int x,int focus,int damp){
    return rs_v_bound(64-rs_v_abs(x-focus)*(2+damp/500),5,64);
}
/* Peak of the actual dry Resonator stereo signal, scaled by MASTER.
 * Logarithmic response: ten motion levels across the audible Q15 range. */
static int rs_v_energy(void){
    uint32_t peak=(uint32_t)le_visual_res_peak*(uint32_t)ab_gain_target>>15;
    if(peak<2)return 0;
    int bits=0;
    while(peak>=2){peak>>=1;++bits;}
    return rs_v_bound(1+bits*9/14,1,10);
}
static void rs_reactive_resonator(int strip,unsigned age){
    const int model=le_param[LP_RES_MODEL];
    const int pos=rs_v_bound(le_param[LP_RES_POS],0,1000);
    const int structure=rs_v_bound(le_param[LP_RES_STRUCT],0,1000);
    const int bright=rs_v_bound(le_param[LP_RES_BRIGHT],0,1000);
    /* Rings' DAMP control is decay time: 100% means minimal loss. */
    const int damp=1000-rs_v_bound(le_param[LP_RES_DAMP],0,1000);
    const int voices=1<<rs_v_bound(le_param[LP_RES_POLY],0,2);
    const int tune=rs_v_bound(le_param[LP_RES_TUNE],-24,24);
    const int focus=pos*64/1000;
    const int e=rs_v_energy();
    const int t=(int)((fm1_ms/(unsigned)(12-tune/4))&63u);
    const int phase=e?t:0;
    if(model==0){
        const int lobes=2+structure/200,shape=2+structure/180;
        const int rx=82+structure/125+e/3,ry=25+(1000-damp)/90+e/4;
        if(strip<0)rs_membrane(120,51,rx,ry,rs_v_ink(RS_V_JADE,20,bright));
        for(int j=1;j<=8;j++){
            int px=0,py=0,cx=120+(pos-500)*(8-j)/350;
            int amp=shape*j/8+(1000-damp)/300;
            uint16_t ink=rs_v_ink(j<3?RS_V_GOLD:j<6?RS_V_LAV:RS_V_JADE,j==8?94:54+j*4+(j<=voices?4:0),bright);
            uint16_t back=rs_tint(ink,62);
            for(int a=0;a<=64;a+=2){
                int r=j==8?rx:rs_v_bound(rx*j/8+amp*rs_sin(a*lobes+j*5+focus)/64+e*rs_sin(a*5+phase+j*5)/64,1,rx-rs_v_abs(cx-120)-1);
                int x=cx+rs_sin(a+16)*r/64,y=51+rs_sin(a)*r*ry/(64*rx);
                if(a)rs_v_line(strip,px,py,x,y,a<=32?back:ink);
                px=x;py=y;
            }
        }
        int sx,sy;
        rs_mallet_pose(pos,age,rs_res_struck,&sx,&sy);
        if(e&&age<600u)rs_v_ellipse(strip,55+rs_res_strike_pos*130/1000,51,3+(int)age/20,2+(int)age/60,rs_v_ink(RS_V_GOLD,20+e*7,bright));
        rs_v_line(strip,120,5,sx,sy,RS_V_GOLD);
        if(strip<0)rs_disk(sx,sy,2,RS_V_GOLD);
        else rs_v_line(strip,sx-2,sy,sx+2,sy,RS_V_GOLD);
    }else if(model==1){
        /* Coupled strings: a fan of secondary resonances radiates from
         * a shared excitation bridge, rather than seven parallel strings. */
        const int hub=55+pos*130/1000,spread=18+structure/55+(1000-damp)/100;
        for(int j=0;j<7;j++){
            int endx=j&1?218:22,endy=48+(j-3)*spread/3;
            int px=hub,py=48;
            int h=2+structure/220+j%3;
            uint16_t ink=rs_v_ink(j==3?RS_V_GOLD:j&1?RS_V_JADE:RS_V_LAV,60+j*4+(j<voices?4:0),bright);
            uint16_t faint=rs_tint(ink,64);
            for(int a=1;a<=24;a++){
                int x=hub+(endx-hub)*a/24;
                int curve=(j-3)*(3+structure/180)*rs_sin(a*32/24)/192;
                int wave=e*rs_sin(a*h+j*7+phase)*rs_sin(a*32/24)*(1500-damp)/6144000;
                int y=rs_v_bound(48+(endy-48)*a/24+curve+wave,2,93);
                rs_v_line(strip,px,py,x,y,a<5?ink:faint);px=x;py=y;
            }
        }
        rs_v_ellipse(strip,hub,48,4+e/3,3+e/4,rs_v_ink(RS_V_GOLD,85,bright));
    }else if(model==2){
        const int harmonic=(model==1?2:3)+structure*(model==1?4:6)/1000;
        const int amp=4+(1000-damp)/200;
        for(int j=0;j<7;j++){
            int cy=14+j*11,px=25,py=cy;
            int h=harmonic+(model==1?j%2:j%4);
            uint16_t ink=rs_v_ink(model==1?(j==3?RS_V_GOLD:RS_V_JADE):(j==3?RS_V_ICE:RS_V_LAV),j==3?98:54+j*4+(j<voices?4:0),bright);
            uint16_t faint=rs_tint(ink,62);
            for(int a=1;a<=24;a++){
                int u=a*64/24,x=25+a*190/24;
                int w=rs_v_focus(u,focus,damp);
                int wave=amp*rs_sin(a*h+j*7+focus/2)+e*rs_sin(a*h+phase+j*7+focus/2);
                int y=rs_v_bound(cy+wave*w*rs_sin(a*32/24)/262144,2,93);
                rs_v_line(strip,px,py,x,y,w<30?faint:ink);
                px=x;py=y;
            }
        }
    }else if(model==3){
        const int ratio=2+structure*5/1000,cx=120+(pos-500)/20;
        const int stiffness=2+damp/500;
        for(int j=0;j<6;j++){
            int px=0,py=0,rx=45+j*4+e,ry=12+j*3+(1000-damp)/180+e/2;
            uint16_t ink=rs_v_ink(j==5?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,43+j*10+(j<voices?4:0),bright);
            for(int a=0;a<=64;a+=2){
                int x=cx+rs_sin(a*ratio+j*3)*rx/64+e*rs_sin(a*ratio+phase+j*3)/64;
                int y=48+rs_sin(a*stiffness+j*5+focus)*ry/64+e*rs_sin(a+phase+j*5)/128;
                if(a)rs_v_line(strip,px,py,x,y,ink);
                px=x;py=y;
            }
        }
    }else{
        const int spacing=23+structure/110,ry=5+(1000-damp)/200,rx=4+structure/250;
        for(int j=0;j<7;j++){
            int x=120+(j-3)*spacing+(pos-500)/50,cy=30+(j*(9+structure/125))%35;
            int w=rs_v_focus(j*64/6,focus,damp);
            int sway=e*w*rs_sin(phase+j*8+focus)/4096;
            int node=rs_v_bound(x+sway,16,223);
            uint16_t ink=rs_v_ink(j==pos*6/1000?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,54+w/2+(j<voices?4:0),bright);
            rs_v_line(strip,x,7,node,cy-ry,rs_v_ink(RS_V_LAV,62,bright));
            rs_v_ellipse(strip,node,cy,rx,ry,ink);
            if(e)rs_v_ellipse(strip,node,cy,rx+3+e/3,ry+4,rs_v_ink(RS_V_JADE,30,bright));
        }
    }
}
static void draw_resonator(void){
    rs_resonator_observe();
    cv_begin(240,VIS_H,C_BG);
    rs_reactive_resonator(-1,rs_res_age());
    cv_blit(0,VIS_Y);
}

