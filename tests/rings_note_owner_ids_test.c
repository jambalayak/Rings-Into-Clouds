#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_note_owner_ids.h"

int main(void)
{
    ric_rings_owner_allocator_t allocator;
    uint16_t held;

    assert(ric_rings_midi_owner_id(0u, 0u) == 1u);
    assert(ric_rings_midi_owner_id(0u, 127u) == 128u);
    assert(ric_rings_midi_owner_id(1u, 0u) == 129u);
    assert(ric_rings_midi_owner_id(15u, 127u) == 2048u);
    assert(ric_rings_midi_owner_id(16u, 0u) == 0u);
    assert(ric_rings_midi_owner_id(0u, 128u) == 0u);

    assert(ric_rings_keyboard_owner_id(0u) == 1u);
    assert(ric_rings_keyboard_owner_id(26u) == 27u);
    assert(ric_rings_keyboard_owner_id(27u) == 0u);
    /* Different source lanes intentionally have independent ID namespaces. */
    assert(ric_rings_keyboard_owner_id(0u) == ric_rings_midi_owner_id(0u, 0u));

    ric_rings_owner_allocator_init(&allocator);
    held = ric_rings_owner_allocator_next(&allocator);
    assert(held == 1u);
    assert(ric_rings_owner_allocator_next(&allocator) == 2u);
    /* A tie/slide or ratchet retains the caller's ID; only a new owner asks
     * for another one. */
    assert(held == 1u);

    allocator.last = 65534u;
    assert(ric_rings_owner_allocator_next(&allocator) == 65535u);
    assert(ric_rings_owner_allocator_next(&allocator) == 0u);
    assert(allocator.last == 65535u);
    assert(ric_rings_owner_allocator_next(&allocator) == 0u);
    assert(ric_rings_owner_allocator_next(0) == 0u);

    puts("note owner IDs: MIDI, keyboard, monotonic generated IDs and exhaustion ok");
    return 0;
}
