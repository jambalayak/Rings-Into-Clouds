/* Compiled only into the temporary host regression, not the firmware. */
#include <assert.h>
static void test_press(unsigned b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void stage6_test(void)
{
    test_press(FW_BTN_SAVE);assert(page==P_PROJECT);
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_SELECT]]+=1;host_frames(2);assert(project_slot==1);
    ls_param[LS_BPM]=111;test_press(FW_BTN_SAVE);assert(project_action==1);
    test_press(FW_BTN_SAVE);assert(project_result==1);
    ls_param[LS_BPM]=112;test_press(FW_BTN_PLAY);assert(project_action==2);
    test_press(FW_BTN_PLAY);assert(project_result==2&&ls_param[LS_BPM]==111);
    test_press(FW_BTN_HOME);assert(page==P_RES);
    for(int s=0;s<4;s++){
        project_slot=s;le_master_amount=100+s;le_drum_kit=s%3;le_drum_send=400+s;
        le_sky_enabled=s&1;le_master_enabled=s&1;le_master_decay=700+s;
        orb_param[OP_BIAS]=200+s;orb_param[OP_DRUM]=s%3;ls_clock_mode=s%3;
        ls_param[LS_BPM]=90+s;ls_pat[7].step[31].note=70+s;ls_drums[7][31]=1u<<s;
        assert(project_save());
    }
    for(int s=0;s<4;s++){
        project_slot=s;assert(project_load_slot());assert(!ls_param[LS_PLAY]);
        assert(le_master_amount==100+s&&le_master_decay==700+s);
        assert(le_drum_kit==s%3&&le_drum_send==400+s);
        assert(le_sky_enabled==(s&1)&&le_master_enabled==(s&1));
        assert(orb_param[OP_BIAS]==200+s&&orb_param[OP_DRUM]==s%3);
        assert(ls_clock_mode==s%3&&ls_param[LS_BPM]==90+s);
        assert(ls_pat[7].step[31].note==70+s&&ls_drums[7][31]==(1u<<s));
    }
    project_slot=0;project_epoch=0;ls_param[LS_BPM]=120;project_load();
    assert(project_slot==3&&ls_param[LS_BPM]==93);
    /* Empty project cannot overwrite live state. */
    host_store_len[1]=0;project_slot=2;assert(!project_load_slot());assert(ls_param[LS_BPM]==93);
    /* Stage 5 LOC1 migration, and subsequent persistent new bank. */
    store_t old;capture_core(&old);old.ls[LS_BPM]=123;
    assert(!fw_store_save(0,&old,sizeof old));host_store_len[1]=0;project_epoch=0;project_load();
    assert(project_slot==0&&ls_param[LS_BPM]==123);assert(project_save());
    /* Actual MIDI input dispatcher: clock/start/stop arrive from the shared ring. */
    ls_clock_mode=1;ls_transport_reset++;host_frames(1);
    host_midi(0xfa,0,0);host_frames(2);assert(ls_param[LS_PLAY]);
    unsigned before=ls_view.steps;host_midi(0xf8,0,0);host_frames(2);assert(ls_view.steps==before+1);
    host_midi(0xfc,0,0);host_frames(2);assert(!ls_param[LS_PLAY]);
    ls_clock_mode=2;ls_transport_reset++;host_frames(1);
    host_midi(0xfa,0,0);host_frames(2);assert(!ls_param[LS_PLAY]);
    midi_in_q[mi_w++%MQ]=0x1fu|0xfau<<8;host_frames(2);assert(ls_param[LS_PLAY]);
    before=ls_view.steps;host_midi(0xf8,0,0);host_frames(2);assert(ls_view.steps==before);
    midi_in_q[mi_w++%MQ]=0x1fu|0xf8u<<8;host_frames(2);assert(ls_view.steps==before+1);
    midi_in_q[mi_w++%MQ]=0x1fu|0xfcu<<8;host_frames(2);assert(!ls_param[LS_PLAY]);
    puts("PASS four projects, settings and patterns, boot restore, empty slot, LOC1 migration, shared MIDI dispatcher");
}
