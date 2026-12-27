#ifndef RS_MIDI_KEYS_H
#define RS_MIDI_KEYS_H
#include <stdint.h>
/* Two physical inputs, sixteen channels, 128 pitches. Main-loop only.
 * A bounded set tracks modulation gate ownership, not the audio voices.
 * A repeated Note On retriggers, but does not allocate a duplicate owner.
 * If saturated, additional onsets still trigger; their gates are untracked.
 * Never evict an existing owner or allow a late Off to release another key. */
#define RS_MIDI_KEYS_CAPACITY 32u
typedef struct { uint16_t key[RS_MIDI_KEYS_CAPACITY]; } rs_midi_keys_t;
static inline void rs_midi_keys_clear(rs_midi_keys_t *s) {
    for(unsigned i=0;i<RS_MIDI_KEYS_CAPACITY;i++) s->key[i]=0;
}
static inline unsigned rs_midi_keys_gate(const rs_midi_keys_t *s) {
    for(unsigned i=0;i<RS_MIDI_KEYS_CAPACITY;i++) if(s->key[i]) return 1;
    return 0;
}
/* Return 1 for accepted Note On (including a retrigger), otherwise 0.
 * Channel filtering remains the caller's policy. Cable: USB=0, TRS=1. */
static inline unsigned rs_midi_keys_event(rs_midi_keys_t *s, unsigned cable,
                                         unsigned status,unsigned d1,unsigned d2) {
    if(cable>1u || status<0x80u || status>=0xf0u || d1>127u || d2>127u) return 0;
    unsigned type=status&0xf0u;
    unsigned group=(cable<<11)|((status&15u)<<7);
    unsigned id=1u+group+d1;
    if(type==0xb0u && (d1==120u || d1==123u)) {
        for(unsigned i=0;i<RS_MIDI_KEYS_CAPACITY;i++)
            if(s->key[i] && ((s->key[i]-1u)&~127u)==group) s->key[i]=0;
        return 0;
    }
    if(type!=0x80u && type!=0x90u) return 0;
    unsigned on=type==0x90u && d2;
    unsigned free_slot=RS_MIDI_KEYS_CAPACITY;
    for(unsigned i=0;i<RS_MIDI_KEYS_CAPACITY;i++) {
        if(s->key[i]==id) { if(!on) s->key[i]=0; return on!=0; }
        if(!s->key[i] && free_slot==RS_MIDI_KEYS_CAPACITY) free_slot=i;
    }
    if(on && free_slot<RS_MIDI_KEYS_CAPACITY) s->key[free_slot]=(uint16_t)id;
    return on!=0;
}
#endif
