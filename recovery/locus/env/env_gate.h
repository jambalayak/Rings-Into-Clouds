/* SPDX-License-Identifier: GPL-3.0-only
 * Shared ENV source selector (standalone candidate).
 * One snapshot per source: bit 0 = current gate; upper 31 bits = trigger
 * generation, incremented for every explicit onset. Only the selected
 * source is consumed. No pulse width or note lifetime is invented here.
 */
#ifndef RS_ENV_GATE_H
#define RS_ENV_GATE_H
#include <stdint.h>
enum { RS_ENV_KEYBOARD, RS_ENV_SEQUENCER, RS_ENV_ORBITER, RS_ENV_SOURCE_COUNT };
typedef struct {
    uint32_t seen;
    uint8_t source, blocked;
} rs_env_gate_t;
typedef struct { uint8_t gate, trigger; } rs_env_gate_input_t;
static inline uint32_t rs_env_gate_publish(uint32_t prior, unsigned gate, unsigned trigger) {
    return ((prior+(trigger?2u:0u))&~1u)|(gate?1u:0u);
}
static inline void rs_env_gate_init(rs_env_gate_t *s) {
    s->seen=0; s->source=RS_ENV_KEYBOARD; s->blocked=0;
}
static inline rs_env_gate_input_t rs_env_gate_read(rs_env_gate_t *s, unsigned selected,
                                                 const uint32_t snapshots[RS_ENV_SOURCE_COUNT]) {
    rs_env_gate_input_t out={0,0};
    if(selected>=RS_ENV_SOURCE_COUNT){
        s->seen=0; s->source=RS_ENV_SOURCE_COUNT; s->blocked=0;
        return out;
    }
    uint32_t current=snapshots[selected];
    if(s->source!=selected){
        /* Drop stale triggers and release the previous source. A held
         * newly selected gate cannot start an envelope merely by selection. */
        s->source=(uint8_t)selected; s->seen=current;
        s->blocked=(uint8_t)(current&1u);
        return out;
    }
    out.trigger=(uint8_t)((current>>1)!=(s->seen>>1));
    s->seen=current;
    if(out.trigger||!(current&1u))s->blocked=0;
    out.gate=(uint8_t)((current&1u)&&!s->blocked);
    return out;
}
#endif
