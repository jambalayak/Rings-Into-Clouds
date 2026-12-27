/* SPDX-License-Identifier: GPL-3.0-only
 * RESONANT SKY shared ENV control generator, independent of native voices.
 * Standalone candidate: no panel, project, trigger routing or DSP integration.
 * One call per control quantum (proposed 1 ms). Durations in quanta.
 */
#ifndef RS_ENV_H
#define RS_ENV_H
#include <stdint.h>
typedef enum { RS_ENV_GATED, RS_ENV_ONE_SHOT, RS_ENV_LOOP } rs_env_mode_t;
typedef enum { RS_ENV_IDLE, RS_ENV_ATTACK, RS_ENV_DECAY, RS_ENV_SUSTAIN, RS_ENV_RELEASE } rs_env_stage_t;
typedef struct {
    uint16_t attack, decay, sustain, release;
    uint8_t mode;
} rs_env_config_t;
typedef struct {
    uint16_t value, target, remaining, duration, step, remainder, error;
    int8_t direction;
    uint8_t stage, gate, mode;
} rs_env_t;
static inline void rs_env_reset(rs_env_t *e) {
    *e=(rs_env_t){0};
}
static inline void rs_env_enter(rs_env_t *e, uint8_t stage, uint16_t target, uint16_t duration) {
    const uint16_t delta=e->value>target?e->value-target:target-e->value;
    e->stage=stage;e->target=target;e->remaining=e->duration=duration;
    e->direction=target>=e->value?1:-1;e->error=0;
    e->step=duration?delta/duration:0;
    e->remainder=duration?delta%duration:0;
    if(!duration)e->value=target;
}
static inline void rs_env_advance(rs_env_t *e, const rs_env_config_t *c) {
    switch(e->stage) {
    case RS_ENV_ATTACK:rs_env_enter(e,RS_ENV_DECAY,c->sustain,c->decay);break;
    case RS_ENV_DECAY:
        if(e->mode==RS_ENV_GATED)e->stage=RS_ENV_SUSTAIN;
        else rs_env_enter(e,RS_ENV_RELEASE,0,c->release);
        break;
    case RS_ENV_RELEASE:
        if(e->mode==RS_ENV_LOOP)rs_env_enter(e,RS_ENV_ATTACK,UINT16_MAX,c->attack);
        else e->stage=RS_ENV_IDLE;
        break;
    default: break;
    }
}
static inline uint16_t rs_env_tick(rs_env_t *e, const rs_env_config_t *c, unsigned gate, unsigned trigger) {
    gate=!!gate;
    if(trigger||(gate&&!e->gate&&c->mode==RS_ENV_GATED)){
        e->mode=c->mode<=RS_ENV_LOOP?c->mode:RS_ENV_GATED;
        rs_env_enter(e,RS_ENV_ATTACK,UINT16_MAX,c->attack);
    }
    if(e->mode==RS_ENV_GATED&&!gate&&(e->gate||trigger)&&
       e->stage!=RS_ENV_IDLE&&e->stage!=RS_ENV_RELEASE)
        rs_env_enter(e,RS_ENV_RELEASE,0,c->release);
    e->gate=(uint8_t)gate;
    /* A zero-period loop is undefined as an oscillator; settle to zero.
     * A later trigger restarts it once a duration is nonzero. */
    if(e->mode==RS_ENV_LOOP&&!c->attack&&!c->decay&&!c->release){
        e->stage=RS_ENV_IDLE;e->remaining=0;e->value=0;return 0;
    }
    /* Resolve instantaneous segments, but never spin on a zero-duration loop. */
    for(unsigned n=0;n<4&&e->stage!=RS_ENV_IDLE&&e->stage!=RS_ENV_SUSTAIN&&!e->remaining;n++)
        rs_env_advance(e,c);
    if(e->stage==RS_ENV_SUSTAIN){e->value=c->sustain;return e->value;}
    if(!e->remaining)return e->value;
    uint32_t error=(uint32_t)e->error+e->remainder;
    uint32_t step=e->step;
    if(error>=e->duration){error-=e->duration;step++;}
    e->error=(uint16_t)error;
    e->value=(uint16_t)((int32_t)e->value+e->direction*(int32_t)step);
    if(!--e->remaining)e->value=e->target;
    /* Finish at the exact endpoint; next quantum resolves the next stage. */
    return e->value;
}
#endif
