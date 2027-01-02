# SPDX-License-Identifier: GPL-3.0-only
"""Display Horizons before Dreams and boot the first Horizons preset."""
import re
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def table(s,name):
    return list(map(int,re.search(name+r'\[\d+\]=\{([0-9,]+)\};',s)[1].split(',')))
def replace_table(s,name,values):
    m=re.search(name+r'\[\d+\]=\{([0-9,]+)\};',s)
    return rep(s,m[0],m[0].replace(m[1],','.join(map(str,values))))
def apply_app(s):
    order=table(s,'rs_factory_order')
    cat=table(s,'rs_factory_category')
    offsets=table(s,'rs_category_offsets')
    assert offsets==[0,11,23,36,48,56,64]
    assert order[:3]==[9,1,15] and order[11]==19
    s=replace_table(s,'rs_factory_order',order[11:23]+order[:11]+order[23:])
    s=replace_table(s,'rs_factory_category',[3-c if c in (1,2) else c for c in cat])
    s=replace_table(s,'rs_category_offsets',[0,12,*offsets[2:]])
    s=rep(s,'rs_category_names[]={"","Dreams","Horizons",','rs_category_names[]={"","Horizons","Dreams",')
    s=rep(s,'rs_category_short[]={"","DRM","HOR",','rs_category_short[]={"","HOR","DRM",')
    s=rep(s,'then select displayed preset 3.','then select the first Horizons preset.')
    s=rep(s,'project_slot=rs_category_slot(2);\n    if(project_load_slot())rs_category_sync();','project_slot=rs_category_slot(0);\n    if(project_load_slot())rs_category_sync();')
    # Only the labels on the Sequencer Routing page, not compact Orbiter destinations.
    s=rep(s,'label[]={"R1 STR","R1 PIT","R2 STR","R2 PIT","DRUMS"}',
            'label[]={"RESO1 STR","RESO1 PIT","RESO2 STR","RESO2 PIT","DRUMS"}')
    # Allow the centre label a slightly wider tile without crossing the value column.
    s=rep(s,'rs_fit(65,12,76,label[k],C_HI);','rs_fit(59,12,82,label[k],C_HI);')
    s=rep(s,'"Stage 14M",RS_PANEL_CHAMP','"Stage 14N",RS_PANEL_CHAMP')
    return s

COMMAND='stage14ncheck'
PASS_TAG='STAGE14N PASS'
TEST=r'''
    if(str_eq(cmd,"stage14ncheck")){
        #define NCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14N fail line %d\n",__LINE__);abort();}}while(0)
        NCHECK(project_active==19&&project_slot==19&&rs_category_index(project_active)==0&&!ls_param[LS_PLAY]);
        NCHECK(str_eq(rs_factory_names[project_active],"Bhairav Bells")&&str_eq(rs_category_names[project_category],"Horizons"));
        NCHECK(rs_category_slot(12)==9&&rs_category_slot(14)==15);
        static const char *const screens[]={"build/host/horizons-first.ppm","build/host/dreams-second.ppm"};
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        in.pressed=FW_BIT(FW_BTN_SAVE);app_frame(&in);in.pressed=0;
        NCHECK(page==P_PROJECT&&project_slot==19&&project_category==1);
        rs_banner_active=0;shown_page=-1;draw_page();host_write_ppm(screens[0]);
        in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        NCHECK(project_slot==9&&project_category==2&&project_active==19);
        shown_page=-1;draw_page();host_write_ppm(screens[1]);
        in.knob[FW_KNOB_PRESET]=-1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        NCHECK(rs_category_index(project_slot)==11&&project_category==1);
        in.knob[FW_KNOB_PRESET]=1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        NCHECK(project_slot==9&&project_category==2);
        in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);in.pressed=0;
        NCHECK(project_active==9&&!ls_param[LS_PLAY]);
        // Route labels fit, and the five independent source selectors retain their mapping.
        const char *const labels[]={"RESO1 STR","RESO1 PIT","RESO2 STR","RESO2 PIT","DRUMS"};
        for(unsigned j=0;j<5;j++)NCHECK(text_w(&FONT_S,labels[j])<=82);
        page=P_SEQ_ROUTING;shown_page=-1;rs_banner_active=0;
        prm_set(O_STRUM,0);prm_set(O_PITCH,0);prm_set(O_DRUM,0);rs_r2_standard=3;
        for(unsigned j=0;j<4;j++){
            in.knob[FW_KNOB_1+j]=1;rs_seq_route_input(&in);in.knob[FW_KNOB_1+j]=0;
            NCHECK(prm_get(O_PITCH)==1&&prm_get(O_STRUM)==(j>=1)&&!!(rs_r2_standard&2)==(j<2)&&!!(rs_r2_standard&1)==(j<3));
        }
        in.knob[FW_KNOB_SELECT]=2;rs_seq_route_input(&in);in.knob[FW_KNOB_SELECT]=0;
        NCHECK(prm_get(O_DRUM)==2);
        draw_page();host_write_ppm("build/host/reso-routing.ppm");
        puts("STAGE14N PASS Horizons preset 1 boot, Dreams second, category jump, continuous scrolling and RESO routing labels");
        #undef NCHECK
    }
'''
def update_host(s):
    # The save/reboot tests must now assert the new boot selection.
    old='VCHECK(project_active==rs_category_slot(2)&&project_slot==project_active&&rs_category_index(project_active)==2'
    assert s.count(old)==2
    s=s.replace(old,'VCHECK(project_active==rs_category_slot(0)&&project_slot==project_active&&rs_category_index(project_active)==0')
    s=rep(s,'names[]={"Dreams","Horizons",','names[]={"Horizons","Dreams",')
    s=rep(s,'abbr[]={"DRM","HOR",','abbr[]={"HOR","DRM",')
    s=rep(s,'screens[]={"build/host/category-dreams.ppm","build/host/category-horizons.ppm",','screens[]={"build/host/category-horizons.ppm","build/host/category-dreams.ppm",')
    s=rep(s,'sizes[]={11,12,13,12,8,8,16}','sizes[]={12,11,13,12,8,8,16}')
    # Mixer and Living Sky regression fixtures retain the same prior sounds.
    s=rep(s,'project_slot=rs_category_slot(2);DCHECK(project_load_slot());','project_slot=15;DCHECK(project_load_slot());')
    s=s.replace('project_slot=rs_category_slot(0);DCHECK(project_load_slot());','project_slot=9;DCHECK(project_load_slot());')
    s=s.replace('project_slot=rs_category_slot(0);LCHECK(project_load_slot());','project_slot=rs_category_slot(12);LCHECK(project_load_slot());')
    s=s.replace('LCHECK(project_active==rs_category_slot(0)&&','LCHECK(project_active==rs_category_slot(12)&&')
    s=s.replace('LCHECK(page==P_VIS&&project_active==rs_category_slot(1)&&','LCHECK(page==P_VIS&&project_active==rs_category_slot(13)&&')
    s=rep(s,'JCHECK(rs_category_slot(0)==9&&rs_category_slot(2)==15);','JCHECK(rs_category_slot(12)==9&&rs_category_slot(14)==15);')
    s=rep(s,'JCHECK(project_active==15&&project_slot==15&&rs_category_index(project_active)==2&&!ls_param[LS_PLAY]);','JCHECK(project_active==19&&project_slot==19&&rs_category_index(project_active)==0&&!ls_param[LS_PLAY]);')
    s=rep(s,'JCHECK(str_eq(rs_factory_names[rs_category_slot(0)],"Ghost Choir")&&str_eq(rs_factory_names[rs_category_slot(2)],"Deep Space"));','JCHECK(str_eq(rs_factory_names[rs_category_slot(12)],"Ghost Choir")&&str_eq(rs_factory_names[rs_category_slot(14)],"Deep Space"));\n        project_slot=15;JCHECK(project_load_slot());')
    s=rep(s,'HOME navigation and preset 3 boot','HOME navigation and current boot policy')
    return s

try:import stage14m_guide_attribution as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=update_host(previous.HOST)+TEST
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
