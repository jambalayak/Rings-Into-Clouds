#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 11F: EDIT toggles shared routing on each sequencer surface."""
def apply(a,rep):
    # High bit holds the route view, low bits retain the Orbiter bank.
    # Melody's existing unused cache entry 11 arms tap vs held note entry.
    a=rep(a,"static const uint8_t rs_seq_route_ids[]={O_STRUM,O_PITCH,O_DRUM};",
        """static int rs_is_seq(int p){return p==P_SEQ||p==P_DRUM_SEQ||panel_is_orbiter(p);}
static const uint8_t rs_seq_route_ids[]={O_STRUM,O_PITCH,O_DRUM};""")
    a=rep(a,"    if((page==P_SEQ||page==P_DRUM_SEQ)&&panel_bank){\n        rs_seq_routes();shown_page=page;return;\n    }\n", "")
    a=rep(a,"    if(panel_is_orbiter(page)){\n        draw_orbiter_panel();",
        """    if(rs_is_seq(page)&&(panel_bank&128u)){
        rs_seq_routes();shown_page=page;le_prepare();return;
    }
    if(panel_is_orbiter(page)){
        draw_orbiter_panel();""")
    a=rep(a,'rs_fit(0,10,240,panel_is_orbiter(page)?"SEL -: X / +: T":"SELECT -: STEPS",C_GRAY);',
        'rs_fit(0,10,240,"EDIT: ON",RS_PANEL_JADE);')
    a=rep(a,'rs_fit(101,59,84,"SEL+ ROUTE",C_GRAY);','rs_fit(101,59,84,"EDIT: OFF",C_GRAY);')
    # The free lower-left tile below T BIAS is directly above routing.
    # Preserve the regular full-size title and last-touched header value.
    start=a.index(b"static void draw_orbiter_panel(void)")
    end=a.index(b"\n}",start)+2
    panel=a[start:end]
    panel=rep(panel,"if(force)lcd_fill(0,0,240,240,C_BG);",
        """if(force){
        lcd_fill(0,0,240,240,C_BG);
        cv_begin(54,26,C_BG);
        cv_text(4,13,&FONT_O,"EDIT: OFF",C_GRAY);
        cv_blit(0,159);le_prepare();
    }""")
    a=a[:start]+panel+a[end:]
    # Route screen owns only K1..K3; SELECT no longer enters/exits it.
    start=a.index(b"    if(in->knob[FW_KNOB_SELECT]){",a.index(b"static void seq_keys("))
    end=a.index(b"    int pat=",start)
    a=a[:start]+a[end:]
    a=rep(a,"        if(page==P_SEQ||page==P_DRUM_SEQ){panel_values[10]=-1;panel_values[12]=panel_values[13]=0;}}",
        "        if(page==P_SEQ||page==P_DRUM_SEQ){panel_values[10]=-1;panel_values[11]=panel_values[12]=panel_values[13]=0;}}")
    a=rep(a,"    const int changing_res_bank=prior_page==P_RES&&page==P_RES&&prior_bank!=panel_bank;",
        """    int seq_edit_switched=0;
    if(!changing_page&&rs_is_seq(page)){
        if(page==P_SEQ){
            /* Preserve the original held EDIT + key step-record gesture.
             * Arm on press; consuming a key cancels the tap on release. */
            if(in->pressed&FW_BIT(FW_BTN_EDIT))panel_values[11]=1;
            if(!(panel_bank&128u)&&(in->held&FW_BIT(FW_BTN_EDIT))&&in->keys_pressed)panel_values[11]=2;
            if(in->released&FW_BIT(FW_BTN_EDIT)){
                seq_edit_switched=panel_values[11]==1;
                panel_values[11]=0;
            }
        }else seq_edit_switched=!!(in->pressed&FW_BIT(FW_BTN_EDIT));
        if(seq_edit_switched){
            panel_bank^=128u;touched=-1;shown_page=-1;
            if(page==P_SEQ||page==P_DRUM_SEQ){panel_values[10]=-1;panel_values[12]=panel_values[13]=0;}
        }
    }
    const int seq_route_edit=rs_is_seq(page)&&(panel_bank&128u);
    const int changing_res_bank=prior_page==P_RES&&page==P_RES&&prior_bank!=panel_bank;""")
    a=rep(a,"    if(page==P_HOME){\n        const int delta=in->knob[FW_KNOB_ALGO];",
        """    if(seq_route_edit||seq_edit_switched){
        if(!seq_edit_switched&&!changing_page)for(unsigned k=0;k<3;k++){
            const int id=rs_seq_route_ids[k],d=in->knob[FW_KNOB_1+k];
            if(d)prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));
        }
    }else if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];""")
    a=rep(a,"if(!changing_page)seq_keys(in);","if(!changing_page&&!seq_route_edit&&!seq_edit_switched)seq_keys(in);")
    a=rep(a,"(page == P_SEQ && (in->held & FW_BIT(FW_BTN_EDIT)))","(seq_route_edit || (page == P_SEQ && (in->held & FW_BIT(FW_BTN_EDIT))))")
    return a
