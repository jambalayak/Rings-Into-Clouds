# SPDX-License-Identifier: GPL-3.0-only
"""Stage 14A: guide diagrams use the actual instrument control geometry."""
import stage13z_manual_startup as previous
startup_patch=previous.startup_patch

DRAW=r'''
/* Guide diagrams keep the real firmware's knob arrangement. Compress only
 * vertical spacing and dial sizes, and omit live values/visualizers. */
static void rs_guide_center(int x,int y,const char* label,uint16_t ink){
    cv_text(x-text_w(&FONT_O,label)/2,y,&FONT_O,label,ink);
}
static void rs_help_cover(void){
    cv_begin(240,96,C_BG);
    if(page==P_GUIDE_RES){
        /* The 2 large controls over the 3 smaller controls correspond to
         * draw_slot() coordinates: 25/147, then 15/95/175. ALG and SEL are
         * text readouts, not extra dials. */
        cv_text(3,1,&FONT_O,"ALG: MODEL",RS_PANEL_JADE);
        cv_text(130,1,&FONT_O,"SEL: VOICES",RS_PANEL_JADE);
        rs_dial(25,35,14,500,0,1000,RS_PANEL_JADE,1);
        rs_dial(147,35,13,500,0,1000,RS_PANEL_JADE,1);
        rs_guide_center(83,22,"FREQ",C_WHITE);
        rs_guide_center(83,39,"OCT +/-",C_GRAY);
        rs_guide_center(204,30,"STRUCT",C_WHITE);
        static const char* const names[]={"BRIGHT","DAMP","POS"};
        for(unsigned i=0;i<3;i++){
            int x=80*(int)i;
            rs_dial(x+15,75,10,500,0,1000,RS_PANEL_JADE,1);
            rs_guide_center(x+53,68,names[i],C_WHITE);
        }
        rs_knob_number(126,16,1,RS_PANEL_JADE);
        for(unsigned i=0;i<3;i++)rs_knob_number(80*(int)i+2,56,i+2,RS_PANEL_JADE);
    }else if(page==P_GUIDE_SKY){
        /* sky_tile(): three 80px tiles over four 60px tiles. Spread and
         * Feedback are the pair of text readouts below those seven dials. */
        static const char* const top[]={"POSITION","SIZE","PITCH"};
        static const char* const lower[]={"IN GAIN","DENSITY","TEXTURE","BLEND"};
        cv_text(3,0,&FONT_T,"ALGO: MODE",RS_PANEL_LILAC);
        cv_text(237-text_w(&FONT_T,"FX: NEXT"),0,&FONT_T,"FX: NEXT",RS_PANEL_LILAC);
        for(unsigned i=0;i<3;i++){
            int x=40+80*(int)i;
            rs_guide_center(x,12,top[i],C_WHITE);
            rs_dial(x,36,12,500,0,1000,RS_PANEL_LILAC,1);
        }
        for(unsigned i=0;i<4;i++){
            int x=30+60*(int)i;
            rs_guide_center(x,51,lower[i],C_WHITE);
            rs_dial(x,72,8,500,0,1000,RS_PANEL_LILAC,1);
        }
        cv_text(59-text_w(&FONT_T,"SPREAD")/2,84,&FONT_T,"SPREAD",C_WHITE);
        cv_text(179-text_w(&FONT_T,"FEEDBACK")/2,84,&FONT_T,"FEEDBACK",C_WHITE);
    }else{
        /* Use the production table for exact horizontal positions, ordering
         * and proportional vertical staggering of the eight Orbiter dials. */
        cv_text(4,1,&FONT_T,"BPM",RS_PANEL_JADE);
        cv_text(236-text_w(&FONT_T,"TRANSPOSE"),1,&FONT_T,"TRANSPOSE",RS_PANEL_LILAC);
        for(unsigned i=0;i<8;i++){
            int x=orb_tiles[i][0]+orb_tiles[i][2]/2;
            int sy=orb_tiles[i][1]+orb_tiles[i][4]+4;
            int y=11+(sy-41)*52/100;
            int r=(orb_tiles[i][4]+1)/2;
            uint16_t ink=i==0||i==3?RS_PANEL_CHAMP:i==2||i==5||i==7?RS_PANEL_LILAC:RS_PANEL_JADE;
            rs_dial(x,y,r,500,0,1000,ink,1);
            /* Keep Deja Vu readable without overlapping the centre Length dial. */
            if(i==0)cv_text(x+r+7,y-6,&FONT_O,orb_names[i],C_WHITE);
            else rs_guide_center(x,y+r+4,orb_names[i],C_WHITE);
        }
    }
    cv_rect(0,95,240,1,C_LINE);cv_blit(0,24);le_prepare();
}
'''
def patch(source):
    s=previous.patch(source)
    start=s.index("/* A static control map in the existing firmware panel style.")
    end=s.index("static void rs_help_draw(void)",start)
    s=s[:start]+DRAW+s[end:]
    assert s.count('"Stage 13Z",RS_PANEL_CHAMP')==1
    return s.replace('"Stage 13Z",RS_PANEL_CHAMP','"Stage 14A",RS_PANEL_CHAMP')

COMMAND="stage14acheck"
PASS_TAG="STAGE14A PASS"
HOST=previous.HOST.replace('"stage13zcheck"','"stage14acheck"').replace('STAGE13Z PASS','STAGE14A PASS')
anchor='                WCHECK(art>100&&body>100);'
assert HOST.count(anchor)==1
HOST=HOST.replace(anchor,anchor+r'''
                /* The guide has a knob cap at every real control centre,
                 * including Orbiter's staggered central Deja Vu/Length. */
                static const uint8_t centers[3][8][2]={
                    {{25,35},{147,35},{15,75},{95,75},{175,75}},
                    {{40,36},{120,36},{200,36},{30,72},{90,72},{150,72},{210,72}},
                    {{120,11},{57,27},{182,27},{120,38},{27,58},{213,58},{87,71},{153,71}}
                };
                unsigned map=page-P_GUIDE_RES;
                for(unsigned k=0;k<(map==0?5u:map==1?7u:8u);k++){
                    unsigned x=centers[map][k][0],y=centers[map][k][1]+24;
                    WCHECK(host_fb[y*240+x]!=C_BG);
                }
''')
