#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_keyboard_owner_state.h"
int main(void)
{
    ric_rings_keyboard_owner_state_t s;
    ric_rings_keyboard_released_owner_t out;
    uint8_t chord[4] = {60u,64u,67u,72u};
    uint8_t other[2] = {60u,65u};
    uint32_t i;
    ric_rings_keyboard_owner_state_init(&s);
    assert(sizeof(s) == 267u);
    assert(ric_rings_keyboard_owner_state_on(&s,0u,chord,4u)==RIC_RINGS_KEYBOARD_OWNER_OK);
    assert(ric_rings_keyboard_owner_state_on(&s,26u,other,2u)==RIC_RINGS_KEYBOARD_OWNER_OK);
    assert(ric_rings_keyboard_owner_state_active(&s,0u));
    assert(ric_rings_keyboard_owner_state_active(&s,26u));
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,60u)==2u);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,64u)==1u);
    assert(ric_rings_keyboard_owner_state_on(&s,0u,chord,4u)==RIC_RINGS_KEYBOARD_OWNER_DUPLICATE);
    /* A changed caller-side chord cannot change the saved key-up snapshot. */
    chord[0]=40u; chord[1]=41u; chord[2]=42u; chord[3]=43u;
    assert(ric_rings_keyboard_owner_state_off(&s,0u,&out)==RIC_RINGS_KEYBOARD_OWNER_OK);
    assert(out.key==0u && out.note_count==4u);
    assert(out.notes[0]==60u && out.notes[1]==64u && out.notes[2]==67u && out.notes[3]==72u);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,60u)==1u);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,64u)==0u);
    assert(ric_rings_keyboard_owner_state_active(&s,26u));
    assert(ric_rings_keyboard_owner_state_off(&s,26u,&out)==RIC_RINGS_KEYBOARD_OWNER_OK);
    assert(out.key==26u && out.note_count==2u && out.notes[0]==60u && out.notes[1]==65u);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,60u)==0u);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,65u)==0u);
    assert(ric_rings_keyboard_owner_state_off(&s,26u,&out)==RIC_RINGS_KEYBOARD_OWNER_NOT_ACTIVE);
    assert(ric_rings_keyboard_owner_state_on(&s,27u,other,2u)==RIC_RINGS_KEYBOARD_OWNER_INVALID);
    assert(ric_rings_keyboard_owner_state_on(&s,1u,other,0u)==RIC_RINGS_KEYBOARD_OWNER_INVALID);
    other[1]=other[0];
    assert(ric_rings_keyboard_owner_state_on(&s,1u,other,2u)==RIC_RINGS_KEYBOARD_OWNER_INVALID);
    /* All 27 physical keys may independently hold the same output pitch. */
    ric_rings_keyboard_owner_state_init(&s);
    chord[0]=48u;
    for(i=0;i<27u;++i)
        assert(ric_rings_keyboard_owner_state_on(&s,i,chord,1u)==RIC_RINGS_KEYBOARD_OWNER_OK);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,48u)==27u);
    assert(ric_rings_keyboard_owner_state_off(&s,13u,&out)==RIC_RINGS_KEYBOARD_OWNER_OK);
    assert(ric_rings_keyboard_owner_state_pitch_owners(&s,48u)==26u);
    puts("Rings compact keyboard owner state: PASS");
    return 0;
}
