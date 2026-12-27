/* SPDX-License-Identifier: GPL-3.0-only */
#include "env.h"
#include "env_gate.h"
#include <assert.h>
#include <stdio.h>
static uint32_t snapshots[RS_ENV_SOURCE_COUNT];
static void publish(unsigned source,unsigned gate,unsigned trigger){
    snapshots[source]=rs_env_gate_publish(snapshots[source],gate,trigger);
}
static void expect(rs_env_gate_t *s,unsigned source,unsigned gate,unsigned trigger){
    rs_env_gate_input_t e=rs_env_gate_read(s,source,snapshots);
    assert(e.gate==gate&&e.trigger==trigger);
}
static uint16_t tick(rs_env_gate_t *s,rs_env_t *e,const rs_env_config_t *c,unsigned source){
    rs_env_gate_input_t in=rs_env_gate_read(s,source,snapshots);
    return rs_env_tick(e,c,in.gate,in.trigger);
}
int main(void){
    rs_env_gate_t s; rs_env_gate_init(&s);
    expect(&s,RS_ENV_KEYBOARD,0,0);
    publish(RS_ENV_KEYBOARD,1,1);
    expect(&s,RS_ENV_KEYBOARD,1,1);
    expect(&s,RS_ENV_KEYBOARD,1,0);
    publish(RS_ENV_SEQUENCER,1,1);
    publish(RS_ENV_ORBITER,1,1);
    expect(&s,RS_ENV_KEYBOARD,1,0);
    expect(&s,RS_ENV_SEQUENCER,0,0);
    expect(&s,RS_ENV_SEQUENCER,0,0);
    publish(RS_ENV_SEQUENCER,1,1);
    expect(&s,RS_ENV_SEQUENCER,1,1);
    publish(RS_ENV_SEQUENCER,0,0);
    expect(&s,RS_ENV_SEQUENCER,0,0);
    expect(&s,RS_ENV_ORBITER,0,0);
    publish(RS_ENV_ORBITER,0,0);
    expect(&s,RS_ENV_ORBITER,0,0);
    publish(RS_ENV_ORBITER,1,1);
    expect(&s,RS_ENV_ORBITER,1,1);
    expect(&s,99,0,0);
    expect(&s,RS_ENV_ORBITER,0,0);
    publish(RS_ENV_ORBITER,0,0);
    expect(&s,RS_ENV_ORBITER,0,0);
    publish(RS_ENV_ORBITER,1,0);
    expect(&s,RS_ENV_ORBITER,1,0);
    snapshots[RS_ENV_ORBITER]=UINT32_MAX;
    expect(&s,RS_ENV_ORBITER,1,1);
    publish(RS_ENV_ORBITER,1,1); /* generation wraps */
    expect(&s,RS_ENV_ORBITER,1,1);
    expect(&s,RS_ENV_ORBITER,1,0);

    for(unsigned i=0;i<RS_ENV_SOURCE_COUNT;i++)snapshots[i]=0;
    rs_env_gate_init(&s);
    rs_env_t e; rs_env_reset(&e);
    const rs_env_config_t gated={4,2,32768,4,RS_ENV_GATED};
    publish(RS_ENV_KEYBOARD,1,1);
    assert(tick(&s,&e,&gated,RS_ENV_KEYBOARD)==16383);
    uint16_t previous=tick(&s,&e,&gated,RS_ENV_KEYBOARD);
    assert(previous==32767);
    publish(RS_ENV_SEQUENCER,1,1); /* stale held note on new source */
    assert(tick(&s,&e,&gated,RS_ENV_SEQUENCER)<previous);
    assert(e.stage==RS_ENV_RELEASE);
    previous=e.value;
    publish(RS_ENV_SEQUENCER,1,1);
    assert(tick(&s,&e,&gated,RS_ENV_SEQUENCER)>previous);
    assert(e.stage==RS_ENV_ATTACK); /* current-level retrigger */
    publish(RS_ENV_SEQUENCER,0,0);
    for(unsigned i=0;i<5;i++)tick(&s,&e,&gated,RS_ENV_SEQUENCER);
    assert(e.value==0&&e.stage==RS_ENV_IDLE);

    const rs_env_config_t one_shot={2,2,32768,2,RS_ENV_ONE_SHOT};
    expect(&s,RS_ENV_ORBITER,0,0);
    publish(RS_ENV_ORBITER,0,1); /* genuine trigger without a sustained gate */
    assert(tick(&s,&e,&one_shot,RS_ENV_ORBITER)>0);
    for(unsigned i=0;i<6;i++)tick(&s,&e,&one_shot,RS_ENV_ORBITER);
    assert(e.value==0&&e.stage==RS_ENV_IDLE);
    const rs_env_config_t loop={2,2,32768,2,RS_ENV_LOOP};
    publish(RS_ENV_ORBITER,0,1);
    assert(tick(&s,&e,&loop,RS_ENV_ORBITER)>0);
    for(unsigned i=0;i<20;i++)tick(&s,&e,&loop,RS_ENV_ORBITER);
    assert(e.stage!=RS_ENV_IDLE);
    puts("ENV selector: keyboard, sequencer, Orbiter, stale gates, wrap, release, retrigger, one-shot and loop PASS");
}
