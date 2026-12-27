#include "midi_keys.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    rs_midi_keys_t s={0};
    assert(sizeof s==64 && !rs_midi_keys_gate(&s));
    assert(rs_midi_keys_event(&s,0,0x90,60,100));
    assert(rs_midi_keys_event(&s,0,0x90,60,100));
    assert(rs_midi_keys_event(&s,1,0x90,60,100));
    assert(rs_midi_keys_event(&s,0,0x91,60,100));
    assert(!rs_midi_keys_event(&s,0,0x90,60,0) && rs_midi_keys_gate(&s));
    assert(!rs_midi_keys_event(&s,0,0x80,60,0) && rs_midi_keys_gate(&s));
    assert(!rs_midi_keys_event(&s,1,0xb0,123,0) && rs_midi_keys_gate(&s));
    assert(!rs_midi_keys_event(&s,0,0xb1,120,0) && !rs_midi_keys_gate(&s));
    assert(!rs_midi_keys_event(&s,0,0xf8,0,0));
    assert(!rs_midi_keys_event(&s,2,0x90,60,100));
    assert(!rs_midi_keys_event(&s,0,0x90,128,100));
    assert(!rs_midi_keys_event(&s,0,0x90,60,128));
    assert(!rs_midi_keys_gate(&s));
    for(unsigned i=0;i<RS_MIDI_KEYS_CAPACITY;i++) assert(rs_midi_keys_event(&s,0,0x90,i,100));
    assert(rs_midi_keys_event(&s,1,0x9f,127,127));
    assert(!rs_midi_keys_event(&s,1,0x8f,127,0) && rs_midi_keys_gate(&s));
    for(unsigned i=0;i<RS_MIDI_KEYS_CAPACITY-1;i++) assert(!rs_midi_keys_event(&s,0,0x80,i,0) && rs_midi_keys_gate(&s));
    assert(!rs_midi_keys_event(&s,0,0x80,RS_MIDI_KEYS_CAPACITY-1,0) && !rs_midi_keys_gate(&s));
    assert(rs_midi_keys_event(&s,1,0x9f,127,127));
    rs_midi_keys_clear(&s);assert(!rs_midi_keys_gate(&s));
    puts("PASS MIDI key ownership, retriggers, USB/TRS and channel isolation, CC120/123, zero-velocity off, saturation and reset (64 bytes)");
}
