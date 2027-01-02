# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13V: explicit overwrite destinations; never auto-allocate on SAVE."""
def patch(source):
    old="""                project_category=6;project_slot=RS_FACTORY_COUNT;
                while(project_slot<RS_PRESET_COUNT-1&&rs_user_occupied(project_slot))project_slot++;
                project_action=0;project_result=3;"""
    new="""                /* A factory record is read-only. Offer an existing user
                   destination first, not the next empty slot. Choosing an
                   empty slot is an explicit browse action, never automatic. */
                project_category=6;project_slot=RS_FACTORY_COUNT;
                for(int s=RS_FACTORY_COUNT;s<RS_PRESET_COUNT;s++){
                    if(rs_user_occupied(s)){project_slot=s;break;}
                }
                project_action=0;project_result=3;"""
    assert source.count(old)==1
    source=source.replace(old,new)
    old='project_result==3?"SELECT USER SLOT"'
    new='project_result==3?"CHOOSE USER SLOT"'
    assert source.count(old)==1
    return source.replace(old,new)
COMMAND="stage13vcheck"
PASS_TAG="STAGE13V PASS"
HOST=r'''
    if(str_eq(cmd,"stage13vcheck")){
        #define VCHECK(c) do {if(!(c)){fprintf(stderr,"save check line %d slot=%d active=%d action=%d result=%d occupied=%u epoch=%u\n",__LINE__,project_slot,project_active,project_action,project_result,project_occupied,project_epoch);abort();}}while(0)
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        #define VTAP(b) do {in.pressed=in.held=FW_BIT(b);app_frame(&in);in.pressed=in.held=0;in.released=FW_BIT(b);app_frame(&in);in.released=0;}while(0)
        uint32_t epoch=project_epoch;
        project_slot=rs_category_slot(0);VCHECK(project_load_slot());
        int factory=project_active;page=P_RES;
        VTAP(FW_BTN_SAVE);VCHECK(page==P_PROJECT&&project_slot==factory);
        VTAP(FW_BTN_SAVE);VCHECK(project_slot==64&&!project_occupied&&project_epoch==epoch&&project_active==factory);
        le_r2_set(LE_R2_POSITION,321);
        VTAP(FW_BTN_SAVE);VCHECK(project_result==1&&project_active==64&&project_occupied==1&&project_epoch==++epoch);
        // Leave SAVE, edit the active user sound, then return without loading.
        VTAP(FW_BTN_FX);VCHECK(page!=P_PROJECT);
        le_r2_set(LE_R2_POSITION,432);
        VTAP(FW_BTN_SAVE);VCHECK(project_slot==64&&project_active==64);
        VTAP(FW_BTN_SAVE);VCHECK(project_action==1&&project_epoch==epoch&&project_occupied==1);
        VTAP(FW_BTN_SAVE);VCHECK(project_result==1&&project_active==64&&project_epoch==++epoch&&project_occupied==1);
        le_r2_set(LE_R2_POSITION,678);
        VTAP(FW_BTN_OCT_UP);VCHECK(project_result==2&&le_r2_get(LE_R2_POSITION)==432);
        // Load a factory sound, then STORE; offer occupied slot, not slot 65.
        in.knob[FW_KNOB_PRESET]=-1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        VTAP(FW_BTN_OCT_UP);VCHECK(project_active<64);
        le_r2_set(LE_R2_POSITION,543);
        VTAP(FW_BTN_SAVE);VCHECK(project_slot==64&&project_active<64&&project_result==3&&project_epoch==epoch);
        VTAP(FW_BTN_SAVE);VCHECK(project_action==1&&project_active<64&&project_epoch==epoch);
        VTAP(FW_BTN_SAVE);VCHECK(project_active==64&&project_result==1&&project_epoch==++epoch&&project_occupied==1);
        // Explicit save-as to slot 65, preserving slot 64 and the current sound.
        in.knob[FW_KNOB_PRESET]=1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        VCHECK(project_slot==65&&project_active==64);
        le_r2_set(LE_R2_POSITION,654);VTAP(FW_BTN_SAVE);
        VCHECK(project_active==65&&project_result==1&&project_epoch==++epoch&&project_occupied==3);
        in.knob[FW_KNOB_SELECT]=-1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        VCHECK(project_slot==64&&project_active==65&&le_r2_get(LE_R2_POSITION)==654);
        VTAP(FW_BTN_SAVE);VCHECK(project_action==1&&project_epoch==epoch);
        // Moving destination cancels pending confirmation.
        in.knob[FW_KNOB_SELECT]=1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        VCHECK(project_slot==65&&!project_action&&project_epoch==epoch);
        in.knob[FW_KNOB_SELECT]=-1;app_frame(&in);in.knob[FW_KNOB_SELECT]=0;
        VTAP(FW_BTN_SAVE);VCHECK(project_action==1&&project_epoch==epoch);
        VTAP(FW_BTN_SAVE);VCHECK(project_active==64&&project_epoch==++epoch&&project_occupied==3);
        // Re-read persisted slot contents and check other slot intact.
        project_scan();VCHECK(project_occupied==3);
        read_bank(0);VCHECK(bank.valid==3&&bank.p[0].r2[LE_R2_POSITION]==654&&bank.p[1].r2[LE_R2_POSITION]==654);
        project_active=-1;project_epoch=0;project_load();
        VCHECK(project_active==64&&project_epoch==epoch&&le_r2_get(LE_R2_POSITION)==654);
        puts("STAGE13V PASS first save, in-place overwrite, factory to occupied destination, explicit save-as, confirmation cancellation, sibling integrity, boot restore");
        #undef VTAP
        #undef VCHECK
    }
'''
