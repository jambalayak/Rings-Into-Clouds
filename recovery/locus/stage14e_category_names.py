# SPDX-License-Identifier: GPL-3.0-only
"""Stage 14E: rename preset categories without changing IDs, records or DSP."""
import stage14d_independent_levels as previous
engine_patch=previous.engine_patch
header_patch=previous.header_patch
def patch(s):
    old=previous.patch(s)
    s=previous.replace(old,'rs_category_names[]={"","Ambient","Cinematic","Gritty","Groove","Synth","User presets"}','rs_category_names[]={"","Dreams","Horizons","Gritty","Groove","Colour","User"}')
    s=previous.replace(s,'rs_category_short[]={"","AMB","CIN","GRIT","GRV","SYN","USR"}','rs_category_short[]={"","DRM","HOR","GRT","GRV","COL","USR"}')
    return previous.replace(s,'"Stage 14D",RS_PANEL_CHAMP','"Stage 14E",RS_PANEL_CHAMP')
COMMAND="stage14echeck"
PASS_TAG="STAGE14E PASS"
HOST=previous.HOST+r'''
    if(str_eq(cmd,"stage14echeck")){
        const char* const names[]={"Dreams","Horizons","Gritty","Groove","Colour","User"};
        const char* const abbr[]={"DRM","HOR","GRT","GRV","COL","USR"};
        const char* const screens[]={"build/host/category-dreams.ppm","build/host/category-horizons.ppm","build/host/category-gritty.ppm","build/host/category-groove.ppm","build/host/category-colour.ppm","build/host/category-user.ppm"};
        const int sizes[]={12,14,17,12,9,16};
        project_slot=rs_category_slot(0);
        if(!project_load_slot())abort();
        page=P_PROJECT;rs_category_sync();
        for(int i=0;i<6;i++){
            if(project_category!=i+1||!str_eq(rs_category_names[i+1],names[i])||!str_eq(rs_category_short[i+1],abbr[i]))abort();
            if(text_w(&FONT_S,names[i])>157||text_w(&FONT_O,abbr[i])>40)abort();
            int count=0;
            for(int k=0;k<RS_PRESET_COUNT;k++)count+=rs_slot_category(k)==(unsigned)(i+1);
            if(count!=sizes[i])abort();
            shown_page=-1;draw_page();host_write_ppm(screens[i]);
            rs_category_move(1);
        }
        if(project_slot!=rs_category_slot(0)||project_category!=1)abort();
        puts("STAGE14E PASS six renamed categories, unchanged membership, heading bounds, category jumps and screenshots");
    }
'''
