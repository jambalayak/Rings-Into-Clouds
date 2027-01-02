# SPDX-License-Identifier: GPL-3.0-only
"""Test-only nonfunctional source change to exercise a real fast UI candidate.
Not a new instrument release. The comment changes no runtime semantics.
"""
def patch(s):
    anchor='static void draw_project(void)'
    assert s.count(anchor)==1
    return s.replace(anchor,'/* Fast UI candidate validation: no runtime change. */\n'+anchor)

COMMAND='stage13ufastsmoke'
PASS_TAG='STAGE13U FAST UI SMOKE PASS'
HOST=r'''
    if(str_eq(cmd,"stage13ufastsmoke")){
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        project_slot=rs_category_slot(rs_category_offsets[1]-1);
        if(!project_load_slot())abort();
        page=P_RES;in.pressed=FW_BIT(FW_BTN_SAVE);app_frame(&in);
        if(page!=P_PROJECT||project_category!=1)abort();
        const int current=project_active;
        in.pressed=0;in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
        if(project_category!=2||project_slot!=rs_category_slot(rs_category_offsets[1])||project_active!=current)abort();
        in.knob[FW_KNOB_PRESET]=0;in.pressed=FW_BIT(FW_BTN_OCT_UP);app_frame(&in);
        if(project_active!=rs_category_slot(rs_category_offsets[1]))abort();
        puts("STAGE13U FAST UI SMOKE PASS");
    }
'''
