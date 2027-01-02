# SPDX-License-Identifier: GPL-3.0-only
"""Cancel stale grid gestures on recall and synchronise recording after MIDI."""
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def apply_app(s):
    s=rep(s,'static uint32_t key_steps_bit(int white);','static uint32_t key_steps_bit(int white);\nstatic void rs_seq_cancel_input(void);')
    s=rep(s,'rs_record_target=RS_REC_OFF;rs_edit_gesture=0;\n    restore_core','rs_record_target=RS_REC_OFF;rs_edit_gesture=0;\n    rs_seq_cancel_input();\n    restore_core')
    s=rep(s,'static int16_t panel_values[14];','''static int16_t panel_values[14];
/* A key held in an older preset cannot own a step in the recalled one.
 * Do not reset this shared cache on unrelated visual panels. */
static void rs_seq_cancel_input(void){
    if(page==P_SEQ||page==P_DRUM_SEQ){
        panel_values[10]=-1;
        panel_values[11]=panel_values[12]=panel_values[13]=0;
    }
}''')
    # Control owns target/page selection; synchronize actual transport and selected
    # pattern just before writing keyboard onsets, after midi_in has run.
    s=rep(s,'''    if(!rs_record_target)return;
    const int play=ls_param[LS_PLAY]!=0;
    if(!play){''','''}
static int rs_record_sync(void){
    const int play=ls_param[LS_PLAY]!=0;
    if(!play){''')
    s=rep(s,'''    rs_record_play=(uint8_t)play;
}
static void rs_record_keys(const fw_input_t* in){
    unsigned hits=0,key=FW_KEYS;''','''    rs_record_play=(uint8_t)play;
    return play;
}
static void rs_record_keys(const fw_input_t* in){
    const int play=rs_record_sync();
    unsigned hits=0,key=FW_KEYS;''')
    s=rep(s,'''    const int play=ls_param[LS_PLAY]!=0;
    unsigned pat=rs_record_pat,step=rs_record_step;''','''    unsigned pat=rs_record_pat,step=rs_record_step;''')
    s=rep(s,'"Stage 14Q",RS_PANEL_CHAMP','"Stage 14R",RS_PANEL_CHAMP')
    return s
COMMAND='stage14rcheck'
PASS_TAG='STAGE14R PASS'
TEST=r'''
    if(str_eq(cmd,"stage14rcheck")){
        #define RCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14R fail line %d slot %d page %d\n",__LINE__,project_slot+1,page);abort();}}while(0)
        fw_input_t f={0};f.master=800;
        /* Regression: release of a held step may not edit the newly recalled
         * preset, even if the pattern and grid page IDs are identical. */
        for(int drums=0;drums<2;drums++){
            int slot=-1,step=-1,pat=-1,lane=0;
            for(int i=0;i<64&&slot<0;i++){
                project_slot=i;RCHECK(project_load_slot());
                int p=ls_param[LS_PATTERN];
                for(int j=0;j<16&&j<ls_pat[p].length;j++){
                    if(!drums&&(ls_pat[p].step[j].flags&LS_ON)){slot=i;step=j;pat=p;break;}
                    if(drums&&ls_drums[p][j]){for(lane=0;!(ls_drums[p][j]&(1u<<lane));lane++);slot=i;step=j;pat=p;break;}
                }
            }
            RCHECK(slot>=0);
            project_slot=(slot+1)%64;RCHECK(project_load_slot());
            page=drums?P_DRUM_SEQ:P_SEQ;shown_page=-1;ls_param[LS_PATTERN]=pat;drum_lane=lane;
            ls_pat[pat].length=16;ls_pat[pat].step[step].flags|=LS_ON;ls_drums[pat][step]|=1u<<lane;
            sel_step=step_page=0;panel_values[10]=-1;panel_values[11]=panel_values[12]=panel_values[13]=0;
            f.keys=f.keys_pressed=FW_BIT(WHITE[step]);app_frame(&f);RCHECK(panel_values[12]&&panel_values[13]);
            project_slot=slot;RCHECK(project_load_slot());
            ls_step_t before=ls_pat[pat].step[step];uint8_t beat=ls_drums[pat][step];
            f.keys=f.keys_pressed=0;f.keys_released=FW_BIT(WHITE[step]);app_frame(&f);f.keys_released=0;
            RCHECK(ls_pat[pat].step[step].flags==before.flags&&ls_pat[pat].step[step].note==before.note&&ls_drums[pat][step]==beat);
        }
        /* The panel and MIDI can arrive in the same input frame. */
        project_slot=0;RCHECK(project_load_slot());page=P_RES;ls_clock_mode=0;midi_ch=0;ls_param[LS_PATTERN]=0;
        ls_param[LS_TRANSPOSE]=0;key_oct=0;ls_pat[0].length=4;ls_pat[2].length=4;ls_pat[3].length=4;
        f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);f.pressed=0;
        f.keys=f.keys_pressed=FW_BIT(0);app_frame(&f);RCHECK(rs_record_step==1);
        ls_step_t old=ls_pat[0].step[1];ls_pat[2].step[0].flags=0;
        midi_in_q[mi_w++%MQ]=0x0cu|(0xc0u<<8)|(2u<<16);
        f.keys=f.keys_pressed=FW_BIT(2);app_frame(&f);
        RCHECK(ls_param[LS_PATTERN]==2&&ls_pat[2].step[0].note==FW_KEY_BASE_NOTE+2&&(ls_pat[2].step[0].flags&LS_ON));
        RCHECK(ls_pat[0].step[1].note==old.note&&ls_pat[0].step[1].flags==old.flags&&rs_record_step==1);
        f.keys=f.keys_pressed=0;midi_in_q[mi_w++%MQ]=0x0fu|(0xfau<<8);app_frame(&f);RCHECK(ls_param[LS_PLAY]);
        host_frames(10);ls_pat[3].step[0].flags=0;
        midi_in_q[mi_w++%MQ]=0x0cu|(0xc0u<<8)|(3u<<16);
        midi_in_q[mi_w++%MQ]=0x0fu|(0xfcu<<8);
        f.keys=f.keys_pressed=FW_BIT(4);app_frame(&f);
        RCHECK(!ls_param[LS_PLAY]&&ls_param[LS_PATTERN]==3&&ls_pat[3].step[0].note==FW_KEY_BASE_NOTE+4&&(ls_pat[3].step[0].flags&LS_ON)&&rs_record_step==1);
        f.keys=f.keys_pressed=0;f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);RCHECK(!rs_record_target);
        /* Every factory preset, each of the three recording targets: real
         * playback and live capture followed by PRST recall while armed.
         * Preserve other track data for all eight patterns. */
        uint32_t epoch=project_epoch;unsigned runs=0;
        for(int i=0;i<64;i++)for(int target=0;target<3;target++){
            project_slot=i;RCHECK(project_load_slot()&&!ls_param[LS_PLAY]);
            page=target==0?P_RES:target==1?P_RES2:P_DRUM;
            ls_clock_mode=0;
            uint8_t drums_before[LS_PATTERNS][LS_STEPS];ls_pattern_t melody_before[LS_PATTERNS];
            for(unsigned p=0;p<LS_PATTERNS;p++)for(unsigned j=0;j<LS_STEPS;j++)drums_before[p][j]=ls_drums[p][j];
            memcpy(melody_before,ls_pat,sizeof melody_before);
            memset(&f,0,sizeof f);f.master=800;f.ms=fm1_ms;
            f.pressed=FW_BIT(FW_BTN_REC);app_frame(&f);RCHECK(rs_record_target==target+1);f.pressed=0;
            unsigned pat=ls_param[LS_PATTERN];unsigned len=ls_pat[pat].length;
            for(unsigned k=0;k<2;k++){
                f.keys=f.keys_pressed=FW_BIT(target==2?WHITE[(i+k)%8]:(i+k)%FW_KEYS);
                app_frame(&f);
                if(target==2)RCHECK(ls_drums[pat][k%len]&(1u<<((i+k)%8)));else RCHECK(ls_pat[pat].step[k%len].flags&LS_ON);
                f.keys=f.keys_pressed=0;host_frames(2);
            }
            f.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&f);f.pressed=0;RCHECK(ls_param[LS_PLAY]);host_frames(10);
            f.keys=f.keys_pressed=FW_BIT(target==2?WHITE[(i+3)%8]:(i+3)%FW_KEYS);
            app_frame(&f);f.keys=f.keys_pressed=0;host_frames(5);
            RCHECK(rs_record_target==target+1&&ls_param[LS_PLAY]);
            for(unsigned p=0;p<LS_PATTERNS;p++)for(unsigned j=0;j<LS_STEPS;j++){
                if(target==2){RCHECK(ls_pat[p].step[j].flags==melody_before[p].step[j].flags&&ls_pat[p].step[j].note==melody_before[p].step[j].note);}
                else RCHECK(ls_drums[p][j]==drums_before[p][j]);
            }
            f.knob[FW_KNOB_PRESET]=1;app_frame(&f);f.knob[FW_KNOB_PRESET]=0;
            RCHECK(!rs_record_target&&!ls_param[LS_PLAY]&&project_active!=i&&project_epoch==epoch);host_frames(3);runs++;
        }
        RCHECK(runs==192);
        printf("STAGE14R PASS %u recording/recall cycles across 64 presets, 2 held-step recall regressions, simultaneous MIDI/keyboard control, no flash writes\n",runs);
        #undef RCHECK
    }
'''
try:import stage14q_sequencer_tools as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=previous.HOST+TEST
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
    GRITTY_SLOTS=previous.GRITTY_SLOTS
    PATCHES_DRIVE=previous.PATCHES_DRIVE
