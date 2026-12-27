/* SPDX-License-Identifier: GPL-3.0-only
 * ENV transport gates only; never alters native note events.
 * Gate time is in scheduler sample-equivalent units (48 internal / 1000
 * external per MIDI clock pulse); no wall-clock free-run in external mode. */
#ifndef RS_ENV_TRANSPORT_H
#define RS_ENV_TRANSPORT_H
#include "env_gate.h"
typedef struct {
    uint32_t standard, orbiter, orb_left;
} rs_env_transport_t;
static inline void rs_env_transport_clear(rs_env_transport_t *s) {
    s->standard &= ~1u;
    s->orbiter &= ~1u;
    s->orb_left=0;
}
static inline void rs_env_transport_tick(rs_env_transport_t *s, unsigned playing,
    unsigned step_due, unsigned step_on, unsigned orb_trigger,
    uint32_t interval, uint32_t quantum) {
    if(!playing){rs_env_transport_clear(s);return;}
    if(step_due)s->standard=rs_env_gate_publish(s->standard,step_on,step_on);
    if(s->orb_left<=quantum){s->orb_left=0;s->orbiter&=~1u;}
    else s->orb_left-=quantum;
    if(orb_trigger&&interval){
        /* Round half up; gate closes at the first tick/pulse at or after it. */
        s->orb_left=(interval>>1)+(interval&1u);
        s->orbiter=rs_env_gate_publish(s->orbiter,1,1);
    }
}
#endif
