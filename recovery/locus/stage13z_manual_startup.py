# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13Z: compact instrument manuals and factory preset 1 on boot."""
import stage13y_panel_guides as previous

# The new boot path is shared with an otherwise unchanged Stage 13T reference
# if the startup sound changes the initial audio state of the render harness.
def startup_patch(s):
    old="""static void app_init(void)
{
    usb_play_enable(1);
    ls_init();
    le_init();
    mod_defaults(&mod_ui);mod_dirty=1;
    project_load();
    project_scan();
    mod_flush();
}"""
    new="""static void rs_startup_load(void)
{
    /* Recover saved epoch and physical MIDI/clock settings without writing
     * flash. The first browser entry is not necessarily factory record 0. */
    project_load();
    project_scan();
    project_slot=rs_category_slot(0);
    if(project_load_slot())rs_category_sync();
}
static void app_init(void)
{
    usb_play_enable(1);
    ls_init();
    le_init();
    mod_defaults(&mod_ui);mod_dirty=1;
    rs_startup_load();
    mod_flush();
}"""
    assert s.count(old)==1
    return s.replace(old,new)

DRAW=r'''
/* A static control map in the existing firmware panel style. No waveform,
 * resonator visualizer, captured image, extra framebuffer or live DSP state. */
static void rs_help_cover(void){
    static const char* const labels[3][10]={
        {"MODEL","VOICES","FREQ","EXCITE",0,"STRUCT","BRIGHT","DAMP","POS",0},
        {"MODE","POS","SIZE","DENS","TEX","INPUT","PITCH","BLEND","SPREAD","FDBK"},
        {"BPM","RATE","T BIAS","JITTER","DEJA VU","X BANK","SPREAD","X BIAS","STEPS","LENGTH"}
    };
    unsigned m=page-P_GUIDE_RES,cols=m==0?4u:5u;
    int w=240/(int)cols;
    uint16_t ink=m==0?RS_PANEL_JADE:RS_PANEL_CHAMP;
    cv_begin(240,96,C_BG);
    for(unsigned row=0;row<2;row++){
        for(unsigned col=0;col<cols;col++){
            unsigned index=row*5+col;
            const char* label=labels[m][index];
            int x=(int)col*w,y=(int)row*48;
            rs_dial(x+w/2,y+16,10,500,0,1000,ink,1);
            if(cols==4)rs_fit(x,y+31,w,label,C_WHITE);
            else cv_text(x+(w-text_w(&FONT_O,label))/2,y+32,&FONT_O,label,C_WHITE);
        }
    }
    cv_rect(0,95,240,1,C_LINE);cv_blit(0,24);le_prepare();
}
static void rs_help_draw(void){
    if(shown_page==page)return;
    unsigned n;const rs_help_t* e=rs_help_entries(page,&n);
    unsigned i=rs_help_scroll<n?rs_help_scroll:n-1;
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,PAGE_TITLE[page],C_WHITE);
    char b[8];fmt_int(b,i+1);cv_text(210-text_w(&FONT_O,b),5,&FONT_O,b,RS_PANEL_CHAMP);
    cv_text(212,5,&FONT_O,"/",RS_PANEL_CHAMP);
    fmt_int(b,n);cv_text(234-text_w(&FONT_O,b),5,&FONT_O,b,RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    rs_help_cover();
    cv_begin(240,96,C_BG);
    cv_text(6,3,&FONT_S,e[i].title,RS_PANEL_JADE);
    cv_text(6,22,&FONT_S,e[i].a,C_WHITE);
    cv_text(6,39,&FONT_S,e[i].b,C_WHITE);
    cv_text(6,56,&FONT_S,e[i].c,C_WHITE);
    cv_text(6,73,&FONT_S,e[i].d,C_WHITE);
    cv_blit(0,120);le_prepare();
    cv_begin(240,24,C_BG);cv_rect(0,0,240,1,C_LINE);
    cv_text(5,5,&FONT_O,"SEL: TOPIC",C_GRAY);
    cv_text(92,5,&FONT_O,"ALGO: JUMP",C_GRAY);
    cv_text(187,5,&FONT_O,"GLO >",C_WHITE);
    cv_blit(0,216);le_prepare();
}
'''
def patch(source):
    s=previous.patch(source)
    start=s.index("/* Actual RESONANT SKY firmware-panel captures;")
    end=s.index("static void rs_system_draw(void)",start)
    s=s[:start]+DRAW+s[end:]
    assert s.count("project_clamp((int)rs_help_scroll+delta,0,n)")==1
    s=s.replace("project_clamp((int)rs_help_scroll+delta,0,n)","project_clamp((int)rs_help_scroll+delta,0,n-1)")
    assert s.count('"Stage 13Y",RS_PANEL_CHAMP')==1
    s=s.replace('"Stage 13Y",RS_PANEL_CHAMP','"Stage 13Z",RS_PANEL_CHAMP')
    return startup_patch(s)

COMMAND="stage13zcheck"
PASS_TAG="STAGE13Z PASS"
HOST=previous.HOST.replace('"stage13ycheck"','"stage13zcheck"').replace('STAGE13Y PASS','STAGE13Z PASS')
start=HOST.index('                const rs_guide_panel_t* ph=')
end=HOST.index('                const char* covers[]=',start)
HOST=HOST[:start]+r'''                /* Entering the guide always shows controls AND a topic. */
                unsigned art=0,body=0;
                for(unsigned y=24;y<120;y++)for(unsigned x=0;x<240;x++)
                    art+=host_fb[y*240+x]!=C_BG;
                for(unsigned y=142;y<216;y++)for(unsigned x=0;x<240;x++)
                    body+=host_fb[y*240+x]!=C_BG;
                WCHECK(art>100&&body>100);
'''+HOST[end:]
HOST=HOST.replace('rs_help_scroll==j+1','rs_help_scroll==(j+1<n?j+1:n-1)').replace('rs_help_scroll==n);','rs_help_scroll==n-1);')
HOST=HOST.replace('        uint32_t epoch=project_epoch;\n        project_slot=rs_category_slot(0);',r'''        VCHECK(project_active==rs_category_slot(0)&&project_slot==project_active&&rs_category_index(project_active)==0&&!ls_param[LS_PLAY]);
        uint32_t epoch=project_epoch;
        project_slot=rs_category_slot(0);''',1)
HOST=HOST.replace('        puts("STAGE13V PASS',r'''        /* New production boot policy: select factory 1 without changing saves. */
        read_bank(0);uint32_t fingerprint=project_fingerprint();
        int clock=ls_clock_mode,channel=midi_ch;
        project_active=-1;project_epoch=0;rs_startup_load();
        VCHECK(project_active==rs_category_slot(0)&&project_slot==project_active&&rs_category_index(project_active)==0);
        VCHECK(!ls_param[LS_PLAY]&&project_epoch==epoch&&project_occupied==3&&ls_clock_mode==clock&&midi_ch==channel);
        read_bank(0);VCHECK(project_fingerprint()==fingerprint);
        puts("STAGE13Z startup PASS cold boot, saved-user reboot, stopped transport and unchanged storage");
        puts("STAGE13V PASS''',1)
