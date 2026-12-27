/* Temporary host instrumentation. Actual button events, production storage
 * code, simulated storage failures; no test hooks in native image. */
#include <assert.h>
static void preset_press(unsigned b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void preset_select(int delta){
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_SELECT]]+=delta;host_frames(2);
}
static void preset_test(void)
{
    assert(project_active==-1);
    preset_press(FW_BTN_SAVE);assert(page==P_PROJECT&&project_occupied==0);
    assert(ls_clock_mode==0);
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_ALGO]]+=2;host_frames(2);
    assert(ls_clock_mode==0);
    ls_param[LS_BPM]=111;orb_param[OP_BIAS]=222;ls_drums[7][31]=4;
    preset_press(FW_BTN_SAVE);assert(project_result==1&&project_occupied==1&&project_active==0);
    ls_param[LS_BPM]=112;orb_param[OP_BIAS]=333;ls_drums[7][31]=8;
    preset_press(FW_BTN_EDIT);
    assert(project_result==2&&ls_param[LS_BPM]==111&&orb_param[OP_BIAS]==222&&ls_drums[7][31]==4);
    /* PLAY is not LOAD. */
    ls_param[LS_BPM]=120;preset_press(FW_BTN_PLAY);assert(ls_param[LS_BPM]==120);
    /* Existing preset needs an explicit overwrite, selection cancels. */
    preset_press(FW_BTN_SAVE);assert(project_action==1&&project_result==0);
    preset_select(1);assert(project_slot==1&&!project_action&&project_active==0);
    preset_press(FW_BTN_EDIT);assert(project_result==-3&&ls_param[LS_BPM]==120);
    ls_param[LS_BPM]=125;preset_press(FW_BTN_SAVE);assert(project_result==1&&project_occupied==3&&project_active==1);
    preset_select(-1);preset_press(FW_BTN_EDIT);assert(project_result==2&&ls_param[LS_BPM]==111&&project_active==0);
    ls_param[LS_BPM]=126;preset_press(FW_BTN_SAVE);assert(project_action==1);
    host_frames(200); /* no hidden short timeout */
    preset_press(FW_BTN_SAVE);assert(project_result==1&&!project_action);
    ls_param[LS_BPM]=127;preset_press(FW_BTN_EDIT);assert(ls_param[LS_BPM]==126);
    /* Failed save never claims success or changes active slot. */
    preset_select(2);host_fail_write=1;preset_press(FW_BTN_SAVE);
    assert(project_result==-1&&project_active==0&&project_occupied==3);
    host_fail_write=2;preset_press(FW_BTN_SAVE);
    assert(project_result==-1&&project_active==0); /* readback mismatch */
    host_fail_write=0;project_scan();
    if(project_occupied&(1u<<2))preset_press(FW_BTN_SAVE);
    preset_press(FW_BTN_SAVE);assert(project_result==1&&project_active==2);
    preset_select(1);ls_param[LS_BPM]=144;preset_press(FW_BTN_SAVE);
    assert(project_occupied==15&&project_active==3);
    /* Last successfully stored preset survives a boot scan. */
    project_active=-1;project_epoch=0;ls_param[LS_BPM]=99;project_load();
    assert(project_active==3&&project_slot==3&&ls_param[LS_BPM]==144);
    preset_press(FW_BTN_HOME);assert(page==P_RES);
    preset_press(FW_BTN_GLO);preset_press(FW_BTN_GLO);assert(page==P_GLOBAL);
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_3]]+=2;host_frames(2);
    assert(ls_clock_mode==2);
    puts("PASS preset workflow: four slots, empty vs saved, separate SAVE/EDIT, overwrite confirmation, failed-write/readback, boot restore and GLOBAL clock");
}
