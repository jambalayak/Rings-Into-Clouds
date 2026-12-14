// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include "firmware/src/rings_note_event_batch.h"

static ric_rings_note_event_t event(uint16_t at, uint8_t kind,
                                    uint8_t source, uint8_t note,
                                    uint8_t velocity)
{
    ric_rings_note_event_t e = {at, kind, source, note, velocity};
    return e;
}

int main(void)
{
    ric_rings_note_event_batch_t batch;
    ric_rings_note_event_batch_init(&batch, 24u);

    /* Out-of-order source arrival is stably sorted by sample position. */
    {
        ric_rings_note_event_t a = event(12, RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_MIDI, 64, 100);
        ric_rings_note_event_t b = event(4, RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_KEYBOARD, 60, 90);
        ric_rings_note_event_t c = event(12, RIC_RINGS_NOTE_OFF,
            RIC_RINGS_NOTE_SOURCE_MIDI, 64, 0);
        assert(ric_rings_note_event_batch_push(&batch, &a));
        assert(ric_rings_note_event_batch_push(&batch, &b));
        assert(ric_rings_note_event_batch_push(&batch, &c));
        assert(batch.count == 3);
        assert(batch.events[0].sample_offset == 4);
        assert(batch.events[1].sample_offset == 12 &&
               batch.events[1].kind == RIC_RINGS_NOTE_ON);
        assert(batch.events[2].sample_offset == 12 &&
               batch.events[2].kind == RIC_RINGS_NOTE_OFF);
    }

    /* Chord fan-out is atomic and preserves member order at one sample. */
    {
        ric_rings_note_event_t chord[3] = {
            {8, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 48, 96},
            {8, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 52, 96},
            {8, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 55, 96}
        };
        assert(ric_rings_note_event_batch_push_many(&batch, chord, 3));
        assert(batch.count == 6);
        assert(batch.events[1].note == 48 &&
               batch.events[2].note == 52 &&
               batch.events[3].note == 55);
    }

    /* Invalid offsets, note data and event kinds do not mutate the batch. */
    {
        const uint8_t before = batch.count;
        ric_rings_note_event_t bad = event(24, RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_MIDI, 60, 100);
        assert(!ric_rings_note_event_batch_push(&batch, &bad));
        bad = event(3, RIC_RINGS_NOTE_OFF,
            RIC_RINGS_NOTE_SOURCE_MIDI, 60, 1);
        assert(!ric_rings_note_event_batch_push(&batch, &bad));
        bad = event(3, 3, RIC_RINGS_NOTE_SOURCE_MIDI, 60, 0);
        assert(!ric_rings_note_event_batch_push(&batch, &bad));
        assert(batch.count == before);
    }

    /* A chord that would exceed capacity is rejected as a whole. */
    {
        ric_rings_note_event_t too_many[RIC_RINGS_NOTE_EVENT_CAPACITY] = {};
        for (uint32_t i = 0; i < RIC_RINGS_NOTE_EVENT_CAPACITY; ++i) {
            too_many[i] = event(20, RIC_RINGS_NOTE_ON,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, (uint8_t)i, 100);
        }
        const uint8_t before = batch.count;
        assert(!ric_rings_note_event_batch_push_many(&batch, too_many, 12));
        assert(batch.count == 0);
        assert(batch.overflow == 1);
        assert(!ric_rings_note_event_batch_push_many(&batch, too_many, 16));
        assert(batch.count == 0);
        assert(batch.overflow == 1);
        assert(!ric_rings_note_event_batch_push(&batch, &too_many[0]));
        assert(batch.count == 0);
    }

    /* Capacity exhaustion poisons the whole block, including single-event
     * appends. A consumer must never see a plausible but incomplete prefix. */
    ric_rings_note_event_batch_init(&batch, 24u);
    {
        ric_rings_note_event_t one = event(0, RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER, 60, 100);
        for (uint32_t i = 0; i < RIC_RINGS_NOTE_EVENT_CAPACITY; ++i)
            assert(ric_rings_note_event_batch_push(&batch, &one));
        assert(!ric_rings_note_event_batch_push(&batch, &one));
        assert(batch.overflow == 1 && batch.count == 0);
    }

    /* Reset is block-local and clears both count and overflow state. */
    ric_rings_note_event_batch_init(&batch, 24u);
    assert(batch.count == 0 && batch.overflow == 0 && batch.block_samples == 24);
    assert(ric_rings_note_event_batch_push(&batch,
        &(ric_rings_note_event_t){23, RIC_RINGS_NOTE_OFF,
          RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 60, 0}));
    assert(batch.events[0].sample_offset == 23);
    ric_rings_note_event_batch_init(&batch, 65536u);
    assert(batch.block_samples == 0);
    assert(!ric_rings_note_event_batch_push(&batch,
        &(ric_rings_note_event_t){0, RIC_RINGS_NOTE_ON,
          RIC_RINGS_NOTE_SOURCE_MIDI, 60, 100}));
    return 0;
}
