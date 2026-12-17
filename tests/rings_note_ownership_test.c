#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_note_ownership.h"
#include "rings_note_owner_ids.h"

int main(void)
{
    ric_rings_note_ownership_t s;
    uint32_t i;

    ric_rings_note_ownership_init(&s);

    /* Two sources may own one pitch. Releasing either alone must not release
     * the shared sounding pitch. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        1u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_KEYBOARD,
        7u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        1u, RIC_RINGS_NOTE_OFF, 60u, 0u) == RIC_RINGS_OWNERSHIP_HELD);
    assert(s.count == 1u);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_KEYBOARD,
        7u, RIC_RINGS_NOTE_OFF, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);
    assert(s.count == 0u);

    /* Owner identity includes source: equal numeric IDs in different lanes
     * are independent. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        3u, RIC_RINGS_NOTE_ON, 64u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        3u, RIC_RINGS_NOTE_ON, 64u, 0u) == RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        3u, RIC_RINGS_NOTE_OFF, 64u, 0u) == RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        3u, RIC_RINGS_NOTE_OFF, 64u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);

    /* A tie-like duplicate does not alter ownership; a ratchet-like explicit
     * reattack is surfaced without allocating a second owner reference. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        9u, RIC_RINGS_NOTE_ON, 67u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        9u, RIC_RINGS_NOTE_ON, 67u, 0u) == RIC_RINGS_OWNERSHIP_DUPLICATE);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        9u, RIC_RINGS_NOTE_ON, 67u, 1u) == RIC_RINGS_OWNERSHIP_RETRIGGER);
    assert(s.count == 1u);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        9u, RIC_RINGS_NOTE_OFF, 67u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);

    /* A chord is one stable source owner with several pitch members. Releasing
     * one member must not end the other chord tones or a shared tone owner. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_ON, 48u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_ON, 55u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_ON, 64u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        2u, RIC_RINGS_NOTE_ON, 55u, 0u) == RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_OFF, 55u, 0u) == RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_OFF, 48u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_OFF, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
        21u, RIC_RINGS_NOTE_OFF, 64u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        2u, RIC_RINGS_NOTE_OFF, 55u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);
    assert(s.count == 0u);

    /* The concrete MIDI mapping distinguishes channels holding the same
     * pitch, while the keyboard mapping distinguishes physical keys. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(0u, 60u), RIC_RINGS_NOTE_ON, 60u, 0u) ==
        RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(1u, 60u), RIC_RINGS_NOTE_ON, 60u, 0u) ==
        RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(0u, 60u), RIC_RINGS_NOTE_OFF, 60u, 0u) ==
        RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        ric_rings_midi_owner_id(1u, 60u), RIC_RINGS_NOTE_OFF, 60u, 0u) ==
        RIC_RINGS_OWNERSHIP_NOTE_OFF);

    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_KEYBOARD,
        ric_rings_keyboard_owner_id(0u), RIC_RINGS_NOTE_ON, 64u, 0u) ==
        RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_KEYBOARD,
        ric_rings_keyboard_owner_id(1u), RIC_RINGS_NOTE_ON, 64u, 0u) ==
        RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_KEYBOARD,
        ric_rings_keyboard_owner_id(0u), RIC_RINGS_NOTE_OFF, 64u, 0u) ==
        RIC_RINGS_OWNERSHIP_HELD);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_KEYBOARD,
        ric_rings_keyboard_owner_id(1u), RIC_RINGS_NOTE_OFF, 64u, 0u) ==
        RIC_RINGS_OWNERSHIP_NOTE_OFF);
    assert(s.count == 0u);

    /* Unmatched release is harmless and cannot release another owner's note. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        4u, RIC_RINGS_NOTE_ON, 72u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        5u, RIC_RINGS_NOTE_OFF, 72u, 0u) == RIC_RINGS_OWNERSHIP_UNMATCHED_OFF);
    assert(s.count == 1u);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        4u, RIC_RINGS_NOTE_OFF, 72u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_OFF);

    /* Every producer lane can occupy its own bounded owner slots. */
    for (i = 0u; i < RIC_RINGS_NOTE_OWNER_CAPACITY; ++i) {
        assert(ric_rings_note_ownership_apply(&s,
            (uint8_t)(RIC_RINGS_NOTE_SOURCE_MIDI + (i % 4u)),
            (uint16_t)(i + 1u), RIC_RINGS_NOTE_ON,
            (uint8_t)(i % 128u), 0u) != RIC_RINGS_OWNERSHIP_INVALID);
    }
    assert(s.count == RIC_RINGS_NOTE_OWNER_CAPACITY);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        1000u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_FULL);
    assert(s.overflow && s.count == 0u);

    /* Overflow poisons the ledger until an explicit reset. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        1u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_INVALID);
    ric_rings_note_ownership_clear(&s);
    assert(!s.count && !s.overflow);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        1u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);

    /* Invalid identity and malformed transitions are rejected. */
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        0u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_INVALID);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        1u, RIC_RINGS_NOTE_OFF, 60u, 1u) == RIC_RINGS_OWNERSHIP_INVALID);
    ric_rings_note_ownership_clear(&s);
    assert(s.count == 0u);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        77u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    assert(s.count == 1u);
    ric_rings_note_ownership_clear(&s);
    assert(s.count == 0u);
    assert(ric_rings_note_ownership_apply(&s, RIC_RINGS_NOTE_SOURCE_MIDI,
        77u, RIC_RINGS_NOTE_ON, 60u, 0u) == RIC_RINGS_OWNERSHIP_NOTE_ON);
    puts("Rings note ownership tests passed");
    return 0;
}
