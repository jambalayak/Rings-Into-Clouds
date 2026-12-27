/* Main-loop producer, audio-tick consumer. Queue real-time bytes in order.
 * 24 PPQN external timing: each sixth pulse advances the Standard grid.
 * No interpolation/free-run when the external source stops. */
volatile int16_t ls_clock_mode;
volatile uint32_t ls_transport_reset;
volatile uint32_t ls_clock_dropped;
static volatile uint32_t clock_w,clock_r;
static uint8_t clock_q[64];
static unsigned ext_sub,ext_mode,reset_seen;
static uint32_t ext_pulses;
void ls_midi_realtime(uint8_t status)
{
    if(status!=0xf8&&status!=0xfa&&status!=0xfb&&status!=0xfc)return;
    if(!ls_clock_mode){
        if(status==0xfa||status==0xfb)ls_param[LS_PLAY]=1;
        if(status==0xfc)ls_param[LS_PLAY]=0;
        return;
    }
    if(clock_w-clock_r>=sizeof clock_q){ls_clock_dropped++;return;}
    clock_q[clock_w%sizeof clock_q]=status;
    RING_PUBLISH();clock_w++;
}
static unsigned clock_event(void)
{
    unsigned pulse=0;
    if(reset_seen!=ls_transport_reset||ext_mode!=(unsigned)ls_clock_mode){
        if(reset_seen!=ls_transport_reset)clock_r=clock_w;
        reset_seen=ls_transport_reset;ext_mode=ls_clock_mode;ext_sub=0;step_i=-1;was_playing=0;pending_t3=0;
        rs_orbiter_reset(&orb);
    }
    if(!ext_mode){clock_r=clock_w;return 0;}
    /* One ordered clock byte per audio tick. Start and Stop never emit a note. */
    if(clock_r!=clock_w){
        RING_PUBLISH();uint8_t s=clock_q[clock_r%sizeof clock_q];clock_r++;
        if(s==0xfa){step_i=-1;was_playing=0;ext_sub=0;rs_orbiter_reset(&orb);ls_param[LS_PLAY]=1;}
        else if(s==0xfb)ls_param[LS_PLAY]=1;
        else if(s==0xfc){ls_param[LS_PLAY]=0;pending_t3=0;}
        else if(s==0xf8&&ls_param[LS_PLAY]){pulse=1;ext_pulses++;}
    }
    return pulse;
}
