# SPDX-License-Identifier: GPL-3.0-only
"""Add engine origins to the existing first visible manual topic."""
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)

def apply_app(s):
    for name,entry in {
        'res':' {"Engine origins","based on Mutable Instruments","Rings, a physical modelling","resonator. adapted for","RESONANT SKY."},',
        'sky':' {"Engine origins","based on Mutable Instruments","Clouds, a granular audio","processor. adapted for","RESONANT SKY."},',
        'orb':' {"Engine origins","based on Mutable Instruments","Marbles, a random trigger","and CV generator. adapted","for RESONANT SKY."},',
    }.items():
        a='static const rs_help_t rs_help_'+name+'[]={\n'
        s=rep(s,a,a+entry+'\n')
    s=rep(s,'"Stage 14J",RS_PANEL_CHAMP','"Stage 14M",RS_PANEL_CHAMP')
    return s

COMMAND='stage14mcheck'
PASS_TAG='STAGE14M PASS'
TEST=r'''
    if(str_eq(cmd,"stage14mcheck")){
        #define MCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14M attribution fail line %d\n",__LINE__);abort();}}while(0)
        static const char *const expected[]={"Rings, a physical modelling","Clouds, a granular audio","Marbles, a random trigger"};
        static const char *const screens[]={"build/host/origins-res.ppm","build/host/origins-sky.ppm","build/host/origins-orb.ppm"};
        static const unsigned count[]={12,16,18};
        static const char *const next[]={"ALGO - Model (R1)","ALGO - Mode","ALGO - BPM"};
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        page=P_RES;rs_banner_active=0;
        #define MTAP() do{in.pressed=in.held=FW_BIT(FW_BTN_GLO);app_frame(&in);in.pressed=in.held=0;in.released=FW_BIT(FW_BTN_GLO);app_frame(&in);in.released=0;}while(0)
        MTAP();MTAP();MTAP();
        for(unsigned j=0;j<3;j++){
            MTAP();MCHECK(page==P_GUIDE_RES+(int)j&&rs_help_scroll==0);
            unsigned n;const rs_help_t* e=rs_help_entries(page,&n);
            MCHECK(n==count[j]&&str_eq(e[0].title,"Engine origins"));
            MCHECK(str_eq(e[0].a,"based on Mutable Instruments")&&str_eq(e[0].b,expected[j]));
            MCHECK(str_eq(e[1].title,next[j]));
            MCHECK(text_w(&FONT_S,e[0].title)<=228&&text_w(&FONT_S,e[0].a)<=228&&text_w(&FONT_S,e[0].b)<=228&&text_w(&FONT_S,e[0].c)<=228&&text_w(&FONT_S,e[0].d)<=228);
            unsigned pixels=0;for(unsigned y=142;y<216;y++)for(unsigned x=0;x<240;x++)pixels+=host_fb[y*240+x]!=C_BG;
            MCHECK(pixels>100);
            host_write_ppm(screens[j]);
            in.knob[FW_KNOB_SELECT]=1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;MCHECK(rs_help_scroll==1);
        }
        MTAP();MCHECK(page==P_GUIDE_ENV&&rs_help_scroll==0);
        unsigned n;const rs_help_t* env=rs_help_entries(page,&n);MCHECK(n==12&&str_eq(env[0].title,"What it does"));
        puts("STAGE14M PASS three engine origin topics, text bounds, next topic, GLO entry reset and ENV unchanged");
        #undef MTAP
        #undef MCHECK
    }
'''
try:import stage14j_drum_keys as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=previous.HOST.replace("all 55 guide entries","all 58 guide entries")+TEST
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
