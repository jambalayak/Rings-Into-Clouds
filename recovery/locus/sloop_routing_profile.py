#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 10P: shared Orbiter/Standard routing bank inside each sequencer."""
def apply(app,rep):
    app=rep(app,"static void draw_page(void)",DRAW+"\nstatic void draw_page(void)")
    app=rep(app,"    draw_header();\n    draw_slots();",
        """    if((page==P_SEQ||page==P_DRUM_SEQ)&&panel_bank){
        rs_seq_routes();shown_page=page;return;
    }
    draw_header();
    draw_slots();""")
    app=rep(app,"    const int drums=page==P_DRUM_SEQ;\n    int pat=",
        """    const int drums=page==P_DRUM_SEQ;
    if(in->knob[FW_KNOB_SELECT]){
        const unsigned next=in->knob[FW_KNOB_SELECT]>0;
        if(panel_bank!=next){
            panel_bank=(uint8_t)next;touched=-1;shown_page=-1;
            panel_values[10]=-1;panel_values[12]=panel_values[13]=0;
        }
        return;
    }
    if(panel_bank){
        for(unsigned k=0;k<4;k++){
            const int d=in->knob[FW_KNOB_1+k];
            const int id=rs_seq_route_ids[k];
            if(d)prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));
        }
        return;
    }
    int pat=""")
    app=rep(app,'            cv_text(175,59,&FONT_S,"PRESET",C_GRAY);',
        '''            rs_fit(104,59,70,"SEL+ ROUTE",C_GRAY);
            cv_text(175,59,&FONT_S,"PRESET",C_GRAY);''')
    app=rep(app,"    if((page==P_SEQ||page==P_DRUM_SEQ)&&!(page==P_SEQ&&",
        "    if((page==P_SEQ||page==P_DRUM_SEQ)&&!panel_bank&&!(page==P_SEQ&&")
    return app

DRAW=r"""/* Same parameters as Orbiter route bank. No copy, new state or DSP. */
static const uint8_t rs_seq_route_ids[]={O_STRUM,O_PITCH,O_DRUM,O_MOD};
static const char* const rs_seq_route_names[]={"STRUM","V/OCT","DRUMS","ORB MOD"};
static void rs_seq_routes(void)
{
    const int force=shown_page!=page;
    if(force){
        cv_begin(240,24,C_BG);
        cv_text(5,4,&FONT_S,page==P_SEQ?"Melody":"Drum Seq",C_WHITE);
        rs_fit(142,4,94,"Routing",RS_PANEL_LILAC);
        cv_rect(0,23,240,1,C_LINE);
        cv_blit(0,0);le_prepare();
        cv_begin(240,40,C_BG);
        rs_fit(0,10,240,"SELECT -: EDIT STEPS",C_GRAY);
        cv_blit(0,200);le_prepare();
    }
    for(unsigned k=0;k<4;k++){
        const int id=rs_seq_route_ids[k],v=prm_get(id);
        if(!force&&panel_values[k]==v)continue;
        panel_values[k]=(int16_t)v;
        const prm_t* p=&PRM[id];
        const uint16_t ink=k==3?RS_PANEL_LILAC:RS_PANEL_JADE;
        cv_begin(240,44,C_BG);
        rs_knob_number(8,5,k+1,ink);
        rs_dial(39,22,13,v,p->lo,p->hi,ink,1);
        rs_fit(65,13,76,rs_seq_route_names[k],C_HI);
        char num[20];
        const char* value=k==3?num:k==2?(v==0?"OFF":v==1?"STANDARD":"ORBITER"):(v==0?"STANDARD":"ORBITER");
        if(k==3)prm_text(num,id,v);
        rs_fit(143,13,94,value,RS_PANEL_CHAMP);
        cv_rect(0,43,240,1,C_LINE);
        cv_blit(0,24+k*44);le_prepare();
    }
}
"""
