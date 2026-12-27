/* SPDX-License-Identifier: GPL-3.0-only */
#include "locus.h"
#include <assert.h>
#include <stdio.h>
extern uint32_t lseq_tick(int32_t*,uint8_t*);
volatile uint8_t le_mod_orbiter_active;
static int32_t note;static uint8_t drum;
static void tick(void){lseq_tick(&note,&drum);}
int main(void){
    ls_init();tick();assert(!le_lfo_clock_flags);
    ls_param[LS_PLAY]=1;tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_RESET));
    tick();assert(le_lfo_clock_flags==LE_LFO_PLAY);
    ls_param[LS_PLAY]=0;tick();assert(!le_lfo_clock_flags);
    ls_clock_mode=1;tick();assert(le_lfo_clock_flags==(LE_LFO_EXT|LE_LFO_RESET));
    ls_midi_realtime(0xfa);tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_EXT|LE_LFO_RESET));
    for(unsigned i=0;i<24;i++){
        ls_midi_realtime(0xf8);tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_EXT|LE_LFO_PULSE));
        tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_EXT));
    }
    ls_midi_realtime(0xfc);tick();assert(le_lfo_clock_flags==LE_LFO_EXT);
    ls_midi_realtime(0xf8);tick();assert(le_lfo_clock_flags==LE_LFO_EXT);
    ls_midi_realtime(0xfb);tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_EXT));
    ls_midi_realtime(0xf8);tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_EXT|LE_LFO_PULSE));
    ls_midi_realtime(0xfa);tick();assert(le_lfo_clock_flags==(LE_LFO_PLAY|LE_LFO_EXT|LE_LFO_RESET));
    puts("PASS production audio-tick clock flags, internal start/stop, external start/pulse/continue/stop");
}
