/* SPDX-License-Identifier: GPL-3.0-only */
#include "env_transport.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    rs_env_transport_t s={0};
    rs_env_transport_tick(&s,1,1,1,1,4800,48);
    assert(s.standard==3&&s.orbiter==3&&s.orb_left==2400);
    for(unsigned i=1;i<50;i++){
        rs_env_transport_tick(&s,1,0,0,0,0,48);
        assert((s.orbiter&1)&&s.standard==3);
    }
    rs_env_transport_tick(&s,1,1,1,0,0,48);
    assert(s.standard==5&&s.orbiter==2); /* adjacent active step retrigger */
    rs_env_transport_tick(&s,1,1,0,1,6001,1000);
    assert(s.standard==4&&s.orb_left==3001&&s.orbiter==5);
    for(unsigned i=0;i<100;i++)rs_env_transport_tick(&s,1,0,0,0,0,0);
    assert(s.orb_left==3001&&s.orbiter==5); /* stalled MIDI clock */
    for(unsigned i=0;i<3;i++)rs_env_transport_tick(&s,1,0,0,0,0,1000);
    assert(s.orb_left==1&&(s.orbiter&1));
    rs_env_transport_tick(&s,1,0,0,0,0,1000);
    assert(!s.orb_left&&s.orbiter==4);
    rs_env_transport_tick(&s,1,1,1,1,4800,48);
    rs_env_transport_tick(&s,1,0,0,1,9600,48);
    assert(s.standard==7&&s.orbiter==9&&s.orb_left==4800);
    rs_env_transport_tick(&s,0,0,0,0,0,0);
    assert(s.standard==6&&s.orbiter==8&&!s.orb_left);
    rs_env_transport_tick(&s,1,0,0,0,0,48);
    assert(s.standard==6&&s.orbiter==8);
    puts("PASS ENV half interval, exact gate boundaries, active-step retrigger, clock stall and stop");
}
