#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_pitch_refcounts.h"

int main(void)
{
    ric_rings_pitch_refcounts_t state;
    const uint8_t keyboard_chord[] = {48u, 55u, 60u, 64u};
    const uint8_t midi_chord[] = {48u, 52u, 60u};
    const uint8_t arp_chord[] = {48u, 59u};
    const uint8_t duplicate[] = {48u, 48u};
    const uint8_t invalid[] = {48u, 128u};

    ric_rings_pitch_refcounts_init(&state);
    assert(!ric_rings_pitch_refcounts_held(&state, 48u));

    /* Different source owners may hold the same pitch concurrently. */
    assert(ric_rings_pitch_refcounts_apply(&state, keyboard_chord, 4u, RIC_RINGS_PITCH_TRANSITION_ACQUIRE) ==
           RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(ric_rings_pitch_refcounts_apply(&state, midi_chord, 3u, RIC_RINGS_PITCH_TRANSITION_ACQUIRE) ==
           RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(ric_rings_pitch_refcounts_apply(&state, arp_chord, 2u, RIC_RINGS_PITCH_TRANSITION_ACQUIRE) ==
           RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(ric_rings_pitch_refcounts_get(&state, 48u) == 3u);
    assert(ric_rings_pitch_refcounts_get(&state, 60u) == 2u);
    assert(ric_rings_pitch_refcounts_held(&state, 52u));
    assert(ric_rings_pitch_refcounts_apply(&state, midi_chord, 3u,
        RIC_RINGS_PITCH_TRANSITION_NO_CHANGE) == RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(ric_rings_pitch_refcounts_get(&state, 48u) == 3u);

    /* Releasing one source leaves shared pitches held by the others. */
    assert(ric_rings_pitch_refcounts_apply(&state, midi_chord, 3u, RIC_RINGS_PITCH_TRANSITION_RELEASE) ==
           RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(ric_rings_pitch_refcounts_get(&state, 48u) == 2u);
    assert(ric_rings_pitch_refcounts_get(&state, 60u) == 1u);
    assert(!ric_rings_pitch_refcounts_held(&state, 52u));

    assert(ric_rings_pitch_refcounts_apply(&state, keyboard_chord, 4u, RIC_RINGS_PITCH_TRANSITION_RELEASE) ==
           RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(ric_rings_pitch_refcounts_get(&state, 48u) == 1u);
    assert(!ric_rings_pitch_refcounts_held(&state, 60u));
    assert(ric_rings_pitch_refcounts_apply(&state, arp_chord, 2u, RIC_RINGS_PITCH_TRANSITION_RELEASE) ==
           RIC_RINGS_PITCH_REFCOUNT_OK);
    assert(!ric_rings_pitch_refcounts_held(&state, 48u));
    assert(!ric_rings_pitch_refcounts_held(&state, 59u));
    assert(!ric_rings_pitch_refcounts_held(&state, 60u));

    /* Invalid and underflowing groups are atomic. */
    assert(ric_rings_pitch_refcounts_apply(&state, duplicate, 2u, RIC_RINGS_PITCH_TRANSITION_ACQUIRE) ==
           RIC_RINGS_PITCH_REFCOUNT_INVALID);
    assert(ric_rings_pitch_refcounts_apply(&state, invalid, 2u, RIC_RINGS_PITCH_TRANSITION_ACQUIRE) ==
           RIC_RINGS_PITCH_REFCOUNT_INVALID);
    assert(ric_rings_pitch_refcounts_apply(&state, keyboard_chord, 4u, RIC_RINGS_PITCH_TRANSITION_RELEASE) ==
           RIC_RINGS_PITCH_REFCOUNT_UNDERFLOW);
    assert(!ric_rings_pitch_refcounts_held(&state, 48u));
    assert(!ric_rings_pitch_refcounts_held(&state, 55u));

    /* Counter overflow is detected before any member of the chord changes. */
    state.count[48u] = UINT16_MAX;
    assert(ric_rings_pitch_refcounts_apply(&state, keyboard_chord, 4u, RIC_RINGS_PITCH_TRANSITION_ACQUIRE) ==
           RIC_RINGS_PITCH_REFCOUNT_OVERFLOW);
    assert(state.count[48u] == UINT16_MAX);
    assert(state.count[55u] == 0u);

    puts("Rings shared pitch reference counts: PASS");
    return 0;
}
