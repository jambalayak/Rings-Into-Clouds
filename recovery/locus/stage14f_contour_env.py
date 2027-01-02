# SPDX-License-Identifier: GPL-3.0-only
"""Stage14F: Contour Env guide and read-only patch assignment feedback."""
import stage14e_category_names as previous
engine_patch=previous.engine_patch
header_patch=previous.header_patch
def rep(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
GUIDE=r'''
static const rs_help_t rs_help_env[]={
 {"What it does","an envelope changes a parameter","over time when triggered by a key,","sequencer or orbiter. patch env","to a destination to hear it."},
 {"K1 - Attack","time to rise from the current","level to maximum modulation.","a long attack creates a swell.",""},
 {"K2 - Decay","time to fall from maximum to","the sustain level after attack.","",""},
 {"K3 - Sustain","the level held while the gate","remains high. this is a level,","not a time setting.",""},
 {"K4 - Release","time to return to zero after","the gate ends. long releases","allow gradual fades.",""},
 {"Mode - Gate / Shot","gate holds at sustain until","the trigger ends. shot runs","attack, decay and release once.",""},
 {"Mode - Loop","attack, decay and release repeat","after a trigger. use slower times","for evolving modulation.",""},
 {"Trigger - KEY / SEQ / ORB","select keyboard, standard","sequencer or orbiter as the","trigger source. press env again","to change mode and trigger."},
 {"How to assign ENV","press env a third time for the","patchbay. choose env as source,","then module, destination and","amount with knobs 1 to 4."},
 {"Modulation amount","positive amounts raise the target;","negative amounts lower it.","zero removes the connection.","edit removes the selected route."},
 {"Try ENV to Sky Blend","enable sky and set a low blend.","choose env, sky, blend, then","increase the amount. use a long","attack for a gradual swell."},
 {"When it is audible","sky accepts env in all modes.","r1 accepts env only in fm voice.","not a volume envelope; natural","resonance decay stays intact."}
};
'''
STATUS=r'''
/* Inspect the existing patch config only. Eligible means the model permits
 * the connection, not that a gate is currently high or Sky is enabled. */
static unsigned rs_env_assignments(unsigned* first,unsigned* eligible){
    unsigned count=0;
    *first=13;*eligible=0;
    for(unsigned i=0;i<mod_ui.count;i++){
        const le_mod_route_t* r=&mod_ui.route[i];
        if(r->source!=8||!r->amount||r->destination>=13)continue;
        if(!count)*first=r->destination;
        if(r->destination>=5||prm_get(R_MODEL)==3){
            if(!*eligible)*first=r->destination;
            ++*eligible;
        }
        ++count;
    }
    return count;
}
static void rs_env_assignment_draw(void){
    unsigned first,eligible,count=rs_env_assignments(&first,&eligible);
    cv_begin(240,50,C_BG);
    cv_text(6,1,&FONT_O,"envelope modulator",RS_PANEL_LILAC);
    if(!count)cv_text(6,17,&FONT_S,"ENV: unassigned",C_GRAY);
    else {
        const char* target=first<5?mod_res_dest[first]:mod_sky_dest[first-5];
        cv_text(6,17,&FONT_S,first<5?"ENV > R1":"ENV > SKY",RS_PANEL_JADE);
        cv_text(76,17,&FONT_S,target,C_WHITE);
        if(count>1){char n[8];fmt_int(n,count);cv_text(192,17,&FONT_S,n,C_WHITE);cv_text(209,17,&FONT_O,"routes",C_GRAY);}
    }
    cv_text(6,35,&FONT_O,!count?"ENV AGAIN: MODE / PATCH":!eligible?"DORMANT: R1 NEEDS FM VOICE":eligible<count?"SOME R1 ROUTES DORMANT":"ENV AGAIN: MODE / PATCH",C_GRAY);
    cv_blit(0,90);le_prepare();
}
'''
COVER=r'''
    }else if(page==P_GUIDE_ENV){
        static const char* const names[]={"ATTACK","DECAY","SUSTAIN","RELEASE"};
        cv_text(5,1,&FONT_O,"envelope modulator",RS_PANEL_LILAC);
        for(unsigned i=0;i<4;i++){
            int x=30+60*(int)i;
            rs_guide_center(x,16,names[i],C_WHITE);
            rs_dial(x,45,10,500,0,1000,RS_PANEL_JADE,1);
            rs_knob_number(x-28,40,i+1,RS_PANEL_JADE);
        }
        cv_text(5,65,&FONT_O,"ENV: MODE / TRIGGER",C_GRAY);
        cv_text(5,80,&FONT_O,"ENV AGAIN: PATCHBAY",C_GRAY);
'''
def patch(source):
    s=previous.patch(source)
    s=rep(s,'P_GUIDE_ORB, P_COUNT','P_GUIDE_ORB, P_GUIDE_ENV, P_COUNT')
    s=rep(s,'[P_GUIDE_ORB] = {-1,-1,-1,-1,-1,-1,-1},','[P_GUIDE_ORB] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_GUIDE_ENV] = {-1,-1,-1,-1,-1,-1,-1},')
    s=rep(s,'"Reverb Sends", "ENV", "ENV Mode"','"Reverb Sends", "Contour Env", "Contour Env Mode"')
    s=rep(s,'"Sky Guide", "Orbiter Guide" };','"Sky Guide", "Orbiter Guide", "Contour Env Guide" };')
    s=rep(s,'static void draw_rs_mod(void){',''+STATUS+'\nstatic void draw_rs_mod(void){\n    if(page==P_ENV||page==P_ENV_CFG)rs_env_assignment_draw();')
    s=rep(s,'static uint8_t rs_help_scroll;',GUIDE+'\nstatic uint8_t rs_help_scroll;')
    s=rep(s,'p>=P_GUIDE_RES&&p<=P_GUIDE_ORB','p>=P_GUIDE_RES&&p<=P_GUIDE_ENV')
    s=rep(s,'    *n=sizeof rs_help_orb/sizeof *rs_help_orb;return rs_help_orb;','    if(p==P_GUIDE_ENV){*n=sizeof rs_help_env/sizeof *rs_help_env;return rs_help_env;}\n    *n=sizeof rs_help_orb/sizeof *rs_help_orb;return rs_help_orb;')
    s=rep(s,'    }else{\n        /* Use the production table for exact horizontal positions',COVER+'    }else{\n        /* Use the production table for exact horizontal positions')
    s=rep(s,'else if(page==P_GUIDE_ORB)page=page_back;','else if(page==P_GUIDE_ORB)page=P_GUIDE_ENV;\n        else if(page==P_GUIDE_ENV)page=page_back;')
    return rep(s,'"Stage 14E",RS_PANEL_CHAMP','"Stage 14F",RS_PANEL_CHAMP')
COMMAND="stage14fcheck"
PASS_TAG="STAGE14F PASS"
HOST=previous.HOST
HOST=rep(HOST,'P_GUIDE_SKY,P_GUIDE_ORB,P_RES};','P_GUIDE_SKY,P_GUIDE_ORB,P_GUIDE_ENV,P_RES};')
HOST=rep(HOST,'for(unsigned i=0;i<7;i++){\n            WTAP(FW_BTN_GLO);','for(unsigned i=0;i<8;i++){\n            WTAP(FW_BTN_GLO);')
HOST=rep(HOST,'centers[3][8][2]','centers[4][8][2]')
HOST=rep(HOST,'{{120,11},{57,27},{182,27},{120,38},{27,58},{213,58},{87,71},{153,72}}','{{120,11},{57,27},{182,27},{120,38},{27,58},{213,58},{87,71},{153,72}},{{30,45},{90,45},{150,45},{210,45}}') if '{153,72}}' in HOST else rep(HOST,'{{120,11},{57,27},{182,27},{120,38},{27,58},{213,58},{87,71},{153,71}}','{{120,11},{57,27},{182,27},{120,38},{27,58},{213,58},{87,71},{153,71}},{{30,45},{90,45},{150,45},{210,45}}')
HOST=rep(HOST,'map==0?5u:map==1?7u:8u','map==0?5u:map==1?7u:map==2?8u:4u')
HOST=rep(HOST,'"build/host/guide-orb-cover.ppm"}','"build/host/guide-orb-cover.ppm","build/host/guide-env-cover.ppm"}')
HOST=rep(HOST,'"build/host/guide-orb-text.ppm"}','"build/host/guide-orb-text.ppm","build/host/guide-env-text.ppm"}')
HOST=HOST.replace('six settings pages, all 43 guide entries','seven settings pages, all 55 guide entries')
HOST+=r'''
    if(str_eq(cmd,"stage14fcheck")){
        unsigned first,eligible;
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        project_slot=rs_category_slot(0);if(!project_load_slot())abort();
        if(rs_env_assignments(&first,&eligible)!=1||first!=2||eligible!=1)abort();
        if(rs_banner_active){rs_banner_start=fm1_ms-2000u;app_frame(&in);}
        in.pressed=FW_BIT(FW_BTN_ENV);app_frame(&in);in.pressed=0;
        if(page!=P_ENV||!str_eq(PAGE_TITLE[page],"Contour Env"))abort();
        shown_page=-1;draw_page();host_write_ppm("build/host/contour-assigned.ppm");
        in.pressed=FW_BIT(FW_BTN_ENV);app_frame(&in);in.pressed=0;
        if(page!=P_ENV_CFG)abort();
        shown_page=-1;draw_page();host_write_ppm("build/host/contour-mode.ppm");
        in.pressed=FW_BIT(FW_BTN_ENV);app_frame(&in);in.pressed=0;
        if(page!=P_PATCH||mod_src!=8||mod_route_amount()==0)abort();
        // UI-only assignment scan: distinguish dormant, mixed and removed.
        prm_set(R_MODEL,0);
        if(rs_env_assignments(&first,&eligible)!=1||eligible!=0||first!=2)abort();
        mod_module=1;mod_dest=5;mod_route_edit(25);
        if(rs_env_assignments(&first,&eligible)!=2||eligible!=1||first!=10)abort();
        mod_route_edit(0);mod_module=0;mod_dest=2;mod_route_edit(0);
        if(rs_env_assignments(&first,&eligible)!=0||eligible||first!=13)abort();
        in.pressed=FW_BIT(FW_BTN_ENV);app_frame(&in);in.pressed=0;
        if(page!=P_ENV)abort();
        shown_page=-1;draw_page();host_write_ppm("build/host/contour-unassigned.ppm");
        puts("STAGE14F PASS Contour Env mode and patch cycle, assigned/dormant/mixed/unassigned states");
    }
'''
