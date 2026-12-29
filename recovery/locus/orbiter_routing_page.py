#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 10Q: Orbiter generator panel, dedicated shared routing and tempo banks."""
def apply(app,rep):
    # Keep the existing panel geometry and encoder/input mapping. Render the
    # output legend instead of six duplicated routing/tempo controls.
    app=rep(app,"    for(int slot=0;slot<14;slot++){","    for(int slot=0;slot<8;slot++){")
    app=rep(app,"static void draw_orbiter_panel(void)",OUTPUTS+"\nstatic void draw_orbiter_panel(void)")
    a=app.index(b"static void draw_orbiter_panel(void)")
    b=app.index(b"\n}\n",a)+3
    panel=app[a:b]
    panel=rep(panel,"    if(force)lcd_fill(0,0,240,240,C_BG);",
              "    if(force){lcd_fill(0,0,240,240,C_BG);rs_orb_outputs();}")
    app=app[:a]+panel+app[b:]
    # The accepted Stage 10P routing renderer is reused; no duplicated values.
    app=rep(app,'page==P_SEQ?"Melody":"Drum Seq",C_WHITE);',
        'panel_is_orbiter(page)?"Orbiter":page==P_SEQ?"Melody":"Drum Seq",C_WHITE);')
    app=rep(app,'rs_fit(0,10,240,"SELECT -: STEPS",C_GRAY);',
        'rs_fit(0,10,240,panel_is_orbiter(page)?"SEL -: X / +: TEMPO":"SELECT -: STEPS",C_GRAY);')
    app=rep(app,"static void draw_page(void)",TEMPO+"\nstatic void draw_page(void)")
    app=rep(app,"    if(panel_is_orbiter(page)){draw_orbiter_panel();shown_page=page;le_prepare();return;}",
        """    if(panel_is_orbiter(page)){
        if(panel_bank==2)rs_seq_routes();
        else if(panel_bank==3)rs_orb_tempo();
        else draw_orbiter_panel();
        shown_page=page;le_prepare();return;
    }""")
    return app

OUTPUTS=r"""/* Output names follow Marbles' T, X and Y groupings, with the actual
 * RESONANT SKY role beneath each. Static labels; not simulated jacks. */
static void rs_orb_outputs(void)
{
    static const char* const names[]={"T1","T2","T3","X1","X2","X3","Y"};
    static const char* const roles[]={"GATE","CLK","GATE","PIT","PIT","CV","CV"};
    cv_begin(240,48,C_BG);
    cv_rect(0,0,240,1,C_LINE);
    cv_rect(99,2,1,44,C_LINE);cv_rect(199,2,1,44,C_LINE);
    rs_fit(0,1,100,"TRIGGERS",RS_PANEL_JADE);
    rs_fit(100,1,100,"PITCH / CV",RS_PANEL_LILAC);
    rs_fit(200,1,40,"MOD",RS_PANEL_CHAMP);
    for(unsigned i=0;i<7;i++){
        int x=i<3?(int)i*33:i<6?100+(int)(i-3)*33:200;
        int w=i==6?40:33;
        rs_fit(x,17,w,names[i],C_WHITE);
        rs_fit(x,32,w,roles[i],C_GRAY);
    }
    cv_blit(0,192);le_prepare();
}
"""

TEMPO=r"""/* The fourth existing Orbiter bank keeps both transport controls, now
 * on their own screen instead of sharing the output legend. */
static void rs_orb_tempo(void)
{
    const int force=shown_page!=page;
    if(force){
        cv_begin(240,24,C_BG);
        cv_text(5,4,&FONT_S,"Orbiter",C_WHITE);
        rs_fit(142,4,94,"Tempo",RS_PANEL_LILAC);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
        cv_begin(240,40,C_BG);
        rs_fit(0,10,240,"SEL -: ROUTE / +: T",C_GRAY);
        cv_blit(0,200);le_prepare();
    }
    for(unsigned k=0;k<2;k++){
        const int id=k?S_TRANSPOSE:S_BPM,v=prm_get(id);
        if(!force&&panel_values[k]==v)continue;
        panel_values[k]=(int16_t)v;
        const prm_t* p=&PRM[id];
        cv_begin(240,88,C_BG);
        rs_knob_number(8,8,k+1,RS_PANEL_JADE);
        rs_dial(52,44,22,v,p->lo,p->hi,RS_PANEL_JADE,1);
        rs_fit(92,17,138,k?"TRANSPOSE":"BPM",C_HI);
        char num[20];prm_text(num,id,v);
        rs_fit(92,52,138,num,RS_PANEL_CHAMP);
        cv_rect(0,87,240,1,C_LINE);
        cv_blit(0,24+88*k);le_prepare();
    }
}
"""
