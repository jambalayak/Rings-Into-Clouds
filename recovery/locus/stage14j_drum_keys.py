# SPDX-License-Identifier: GPL-3.0-only
"""Direct drum keybed audition and displayed preset 1/3 swap."""
import re
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def apply_app(s):
    m=re.search(r'rs_factory_order\[64\]=\{([0-9,]+)\};',s)
    order=list(map(int,m[1].split(',')))
    assert order[:3]==[15,1,9]
    order[0],order[2]=order[2],order[0]
    s=rep(s,m[0],'rs_factory_order[64]={'+','.join(map(str,order))+'};')
    s=rep(s,'/* Recover saved epoch and physical MIDI/clock settings without writing\n     * flash. The first browser entry is not necessarily factory record 0. */','/* Recover persistent settings without writing flash, then select displayed preset 3. */')
    s=rep(s,'project_slot=rs_category_slot(0);\n    if(project_load_slot())rs_category_sync();','project_slot=rs_category_slot(2);\n    if(project_load_slot())rs_category_sync();')
    s=rep(s,'const unsigned drum_audition=page==P_DRUM&&(in->held&FW_BIT(FW_BTN_EDIT));','const unsigned drum_audition=page==P_DRUM;')
    s=rep(s,'if(in->keys_pressed&FW_BIT(WHITE[lane]))le_drum_hit(lane,110);','/* Both banks of eight white keys mirror the drum grid.\n               Simultaneous duplicate presses enqueue only a single hit. */\n            if(in->keys_pressed&(FW_BIT(WHITE[lane])|FW_BIT(WHITE[lane+8])))le_drum_hit(lane,110);')
    s=rep(s,'"HOLD EDIT: PADS"','"WHITE KEYS: DRUMS"')
    s=rep(s,'"Stage 14I",RS_PANEL_CHAMP','"Stage 14J",RS_PANEL_CHAMP')
    return s
COMMAND='stage14jcheck'
PASS_TAG='STAGE14J PASS'
TEST=r'''
    if(str_eq(cmd,"stage14jcheck")){
        #define JCHECK(c) do {if(!(c)){fprintf(stderr,"Stage14J fail %d slot %d page %d\n",__LINE__,project_slot+1,page);abort();}}while(0)
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        JCHECK(rs_category_slot(0)==9&&rs_category_slot(2)==15);
        JCHECK(project_active==15&&project_slot==15&&rs_category_index(project_active)==2&&!ls_param[LS_PLAY]);
        JCHECK(str_eq(rs_factory_names[rs_category_slot(0)],"Ghost Choir")&&str_eq(rs_factory_names[rs_category_slot(2)],"Deep Space"));
        #define JTAP(b) do {in.pressed=in.held=FW_BIT(b);app_frame(&in);in.pressed=in.held=0;in.released=FW_BIT(b);app_frame(&in);in.released=0;}while(0)
        JTAP(FW_BTN_HOME);JCHECK(page==P_RES2);
        JTAP(FW_BTN_HOME);JCHECK(page==P_DRUM);
        /* Actual input frames, no direct trigger injection. Isolate the drums. */
        in.keys=in.keys_pressed=0;le_drum_volume=1000;
        ls_param[LS_PLAY]=0;ls_param[LS_CHANCE]=1;
        for(unsigned i=0;i<8;i++)le_drum_part[i]=100;
        host_frames(8);
        for(unsigned kit=0;kit<4;kit++){
            le_drum_kit=kit;
            for(unsigned j=0;j<16;j++){
                uint8_t before[8];for(unsigned k=0;k<8;k++)before[k]=le_visual_drum_hit[k];
                in.keys=in.keys_pressed=FW_BIT(WHITE[j]);app_frame(&in);
                JCHECK((ls_view.arp_keys&0x07ffffffu)==0);
                host_frames(5);
                for(unsigned k=0;k<8;k++)JCHECK((uint8_t)(le_visual_drum_hit[k]-before[k])==(k==(j&7)));
                in.keys=in.keys_pressed=0;in.keys_released=FW_BIT(WHITE[j]);app_frame(&in);in.keys_released=0;
            }
        }
        uint8_t before[8];for(unsigned k=0;k<8;k++)before[k]=le_visual_drum_hit[k];
        for(unsigned j=0;j<11;j++)in.keys|=FW_BIT(BLACK[j]);
        in.keys_pressed=in.keys;app_frame(&in);host_frames(5);
        for(unsigned k=0;k<8;k++)JCHECK(le_visual_drum_hit[k]==before[k]);
        in.keys=in.keys_pressed=0;app_frame(&in);
        for(unsigned j=0;j<16;j++)in.keys|=FW_BIT(WHITE[j]);
        in.keys_pressed=in.keys;app_frame(&in);host_frames(5);
        /* Existing closed-hat choke intentionally suppresses simultaneous open hat. */
        for(unsigned k=0;k<8;k++)JCHECK((uint8_t)(le_visual_drum_hit[k]-before[k])==(k!=4));
        in.keys=in.keys_pressed=0;app_frame(&in);
        JTAP(FW_BTN_HOME);JCHECK(page==P_VIS);
        JTAP(FW_BTN_HOME);JCHECK(page==P_RES);
        ls_param[LS_CHANCE]=0;
        uint8_t res=le_visual_res_hit;
        in.keys=in.keys_pressed=FW_BIT(WHITE[0]);app_frame(&in);host_frames(5);
        JCHECK(le_visual_res_hit!=res);
        in.keys=in.keys_pressed=0;app_frame(&in);
        puts("STAGE14J PASS 64 white-key hits, both rows/all kits, black-key isolation, duplicate suppression, HOME navigation and preset 3 boot");
        #undef JTAP
        #undef JCHECK
    }
'''
def update_host(s):
    assert s.count('VCHECK(project_active==rs_category_slot(0)&&project_slot==project_active&&rs_category_index(project_active)==0')==2
    s=s.replace('VCHECK(project_active==rs_category_slot(0)&&project_slot==project_active&&rs_category_index(project_active)==0','VCHECK(project_active==rs_category_slot(2)&&project_slot==project_active&&rs_category_index(project_active)==2')
    return s+TEST
try:import stage14i_atmosphere as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=update_host(previous.HOST)
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
