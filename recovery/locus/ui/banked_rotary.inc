/* Stage 9A: bounded RGB565 tiles, no new framebuffer or mutable state.
 * Number badges follow the active bank, not the visible slot. */
#define RS_PANEL_JADE RGB(91,205,180)
#define RS_PANEL_LILAC RGB(178,162,226)
#define RS_PANEL_CHAMP RGB(238,208,151)
#define RS_PANEL_CAP RGB(37,62,68)
#define RS_PANEL_EDGE RGB(78,105,109)
#define RS_PANEL_SHADE RGB(12,25,29)
#define RS_DIM_CAP RGB(17,31,34)
#define RS_DIM_EDGE RGB(27,45,48)
#define RS_DIM_TEXT RGB(70,84,86)

/* 270-degree clockwise dial, starting lower-left (Q6). */
static const int8_t rs_dial_xy[17][2]={
    {-45,45},{-57,30},{-63,13},{-64,-6},{-59,-25},{-49,-41},
    {-36,-53},{-19,-61},{0,-64},{19,-61},{36,-53},{49,-41},
    {59,-25},{64,-6},{63,13},{57,30},{45,45}
};
static void rs_disk(int cx,int cy,int r,uint16_t color)
{
    int x=r;
    for(int y=0;y<=r;y++){
        while(x*x+y*y>r*r)x--;
        cv_rect(cx-x,cy+y,2*x+1,1,color);
        if(y)cv_rect(cx-x,cy-y,2*x+1,1,color);
    }
}
static void rs_dial(int cx,int cy,int r,int32_t v,int32_t lo,int32_t hi,uint16_t color,unsigned active)
{
    unsigned pos=hi>lo?(unsigned)((v<lo?0:v>hi?hi-lo:v-lo)*256/(hi-lo)):0;
    for(unsigned i=0;i<17;i++){
        int x=rs_dial_xy[i][0],y=rs_dial_xy[i][1];
        uint16_t tick=active&&i*16<=pos?color:C_LINE;
        cv_line(cx+x*(r+2)/64,cy+y*(r+2)/64,cx+x*(r+4)/64,cy+y*(r+4)/64,tick);
    }
    rs_disk(cx,cy+1,r,RS_PANEL_SHADE);
    rs_disk(cx,cy,r-1,active?RS_PANEL_EDGE:RS_DIM_EDGE);
    rs_disk(cx,cy,r-3,active?RS_PANEL_CAP:RS_DIM_CAP);
    unsigned i=pos>>4,frac=pos&15;
    int x=rs_dial_xy[i][0],y=rs_dial_xy[i][1];
    if(i<16){
        x+=(rs_dial_xy[i+1][0]-x)*(int)frac/16;
        y+=(rs_dial_xy[i+1][1]-y)*(int)frac/16;
    }
    cv_line(cx+x*3/64,cy+y*3/64,cx+x*(r-4)/64,cy+y*(r-4)/64,active?C_WHITE:RS_DIM_TEXT);
}
/* Fit long enum values to their own tile; never paint over another control.
 * The number is a physical K1-K4 legend, not a parameter index. */
static void rs_fit(int x,int y,int width,const char* src,uint16_t color)
{
    char text[20];
    str_cpy(text,src,sizeof text);
    unsigned n=str_len(text);
    while(n && text_w(&FONT_S,text)>width)text[--n]=0;
    if(n)cv_text(x+(width-text_w(&FONT_S,text))/2,y,&FONT_S,text,color);
}
static void rs_knob_number(int x,int y,unsigned k,uint16_t color)
{
    static const uint16_t glyph[4]={0x2c97u,0x73e7u,0x73cfu,0x5bc9u};
    uint16_t bits=glyph[k-1u];
    for(unsigned j=0;j<5;j++)for(unsigned i=0;i<3;i++)
        if(bits&(1u<<(14u-j*3u-i)))cv_rect(x+(int)i*2,y+(int)j*2,2,2,color);
}
static void draw_slot(int slot,int id,int32_t v)
{
    const int knob=slot>=3;
    const unsigned key=panel_slot_key(page,panel_bank,slot);
    const int hot=key&&slot==touched&&fm1_ms-touched_ms<1500u;
    int x=knob?(slot-3)*60:slot*80, y=knob?26:90;
    int w=knob?60:80,h=knob?60:50;
    /* Frequency and Structure above the three smaller resonator controls;
     * model and voice selectors are on their own K1/K2 bank. */
    if(page==P_RES){
        if(slot<2){x=slot*120;y=24;w=120;h=20;}
        else if(slot<4){x=(slot-2)*120;y=44;w=120;h=50;}
        else{x=(slot-4)*80;y=94;w=80;h=50;}
    }
    cv_begin((uint32_t)w,(uint32_t)h,C_BG);
    if(id>=0){
        const prm_t* p=&PRM[id];
        const char* l=prm_label(id);
        char value[20];
        uint16_t accent=hot?RS_PANEL_CHAMP:page==P_RES?RS_PANEL_JADE:
            page==P_LOC_A||page==P_LOC_B?RS_PANEL_LILAC:RS_PANEL_JADE;
        prm_text(value,id,v);
        uint16_t text=key?C_HI:RS_DIM_TEXT;
        uint16_t val=key?C_WHITE:RS_DIM_TEXT;
        if(!key)accent=RS_DIM_EDGE;
        if(page==P_RES&&slot<2){
            /* Compact switch readout, no duplicate heading. */
            rs_fit(12,2,w-14,value,hot?RS_PANEL_CHAMP:text);
            if(key)rs_knob_number(1,4,key,accent);
        }else if(page==P_RES){
            if(slot==2)l="FREQ";
            if(slot==3)l="STRUCT";
            if(slot==4)l="BRIGHT";
            if(slot==5)l="DAMP";
            if(slot==6)l="POS";
            int big=slot==2, r=big?18:slot==3?15:10;
            int cx=slot<4?27:15, cy=25;
            rs_dial(cx,cy,r,v,p->lo,p->hi,accent,key!=0);
            int tx=slot<4?53:30;
            rs_fit(tx,4,w-tx-2,l,text);
            rs_fit(tx,27,w-tx-2,value,val);
            if(key)rs_knob_number(1,1,key,accent);
        }else if(knob){
            rs_fit(1,1,w-2,l,text);
            rs_dial(w/2,30,10,v,p->lo,p->hi,accent,key!=0);
            if(key)rs_knob_number(2,25,key,accent);
            rs_fit(1,44,w-2,value,val);
        }else if(p->fmt!=F_ENUM&&p->fmt!=F_NOTE&&p->fmt!=F_MIDI){
            rs_dial(17,25,10,v,p->lo,p->hi,accent,key!=0);
            if(id==D_SEND)l="SEND";
            if(key)rs_knob_number(1,1,key,accent);
            rs_fit(33,4,w-35,l,text);
            rs_fit(33,27,w-35,value,val);
        }else{
            rs_fit(12,5,w-14,l,text);
            rs_fit(12,25,w-14,value,hot?RS_PANEL_CHAMP:val);
            if(key)rs_knob_number(1,20,key,accent);
        }
    }
    cv_blit((uint32_t)x,(uint32_t)y);
}
