#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/rings_note_group_batch.h"

#define TEST_MIDI_RING_CAPACITY 64u /* pinned felucca-bsp/chip/usb.c: MQ */

static ric_rings_note_group_t group(uint16_t at, uint8_t kind, uint8_t source,
                                    uint8_t velocity, uint8_t base)
{
    ric_rings_note_group_t g = {at, (uint16_t)base + 1u, kind, source, 4u, velocity,
        {base, (uint8_t)(base + 3u), (uint8_t)(base + 7u), (uint8_t)(base + 10u)}};
    return g;
}

int main(void)
{
    ric_rings_note_group_batch_t batch;
    ric_rings_note_group_t release, onset, bad;
    uint32_t packet, i;

    assert(sizeof(ric_rings_note_group_t) == 12u);
    assert(sizeof(batch) == 1540u);
    assert(RIC_RINGS_NOTE_GROUP_CAPACITY == TEST_MIDI_RING_CAPACITY * 2u);

    ric_rings_note_group_batch_init(&batch, 64u);
    release = group(12u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 0u, 60u);
    onset = group(12u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 100u, 62u);
    assert(ric_rings_note_group_batch_push(&batch, &release));
    assert(ric_rings_note_group_batch_push(&batch, &onset));
    assert(batch.count == 2u);
    assert(batch.groups[0].kind == RIC_RINGS_NOTE_OFF);
    assert(batch.groups[1].kind == RIC_RINGS_NOTE_ON);
    assert(batch.groups[0].notes[3] == 70u);

    /* Worst MIDI burst: 64 queued packets, each a repeated four-note chord
     * onset; every packet can stage one grouped release and one grouped onset. */
    ric_rings_note_group_batch_init(&batch, 64u);
    for (packet = 0; packet < TEST_MIDI_RING_CAPACITY; ++packet) {
        release.sample_offset = (uint16_t)(packet % 64u);
        onset.sample_offset = (uint16_t)(packet % 64u);
        assert(ric_rings_note_group_batch_push(&batch, &release));
        assert(ric_rings_note_group_batch_push(&batch, &onset));
    }
    assert(batch.count == RIC_RINGS_NOTE_GROUP_CAPACITY);
    assert(!batch.overflow);
    for (i = 1; i < batch.count; ++i)
        assert(batch.groups[i - 1u].sample_offset <= batch.groups[i].sample_offset);

    /* One more group poisons the whole block, never exposing a prefix. */
    assert(!ric_rings_note_group_batch_push(&batch, &onset));
    assert(batch.count == 0u && batch.overflow);
    assert(!ric_rings_note_group_batch_push(&batch, &onset));

    ric_rings_note_group_batch_init(&batch, 64u);
    bad = onset;
    bad.note_count = 5u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));
    assert(batch.count == 0u && !batch.overflow);

    bad = onset;
    bad.notes[2] = 128u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));

    bad = onset;
    bad.velocity = 0u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));

    /* Grouped chord pitches must be unique; otherwise a renderer could
     * apply the same note-on/off more than once from one logical chord. */
    bad = onset;
    bad.notes[2] = bad.notes[1];
    assert(!ric_rings_note_group_batch_push(&batch, &bad));

    /* Out-of-order insertion sorts by sample offset while preserving
     * producer order for every event sharing that offset. */
    ric_rings_note_group_batch_init(&batch, 64u);
    release = group(20u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_MIDI, 0u, 60u);
    onset = group(20u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 100u, 62u);
    bad = group(8u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 90u, 64u);
    assert(ric_rings_note_group_batch_push(&batch, &release));
    assert(ric_rings_note_group_batch_push(&batch, &bad));
    assert(ric_rings_note_group_batch_push(&batch, &onset));
    assert(batch.count == 3u);
    assert(batch.groups[0].sample_offset == 8u);
    assert(batch.groups[1].sample_offset == 20u);
    assert(batch.groups[2].sample_offset == 20u);
    assert(batch.groups[1].kind == RIC_RINGS_NOTE_OFF);
    assert(batch.groups[2].kind == RIC_RINGS_NOTE_ON);
    assert(batch.groups[1].owner_id == release.owner_id);
    assert(batch.groups[2].owner_id == onset.owner_id);

    /* The last legal sample is accepted; the exclusive block end is not. */
    ric_rings_note_group_batch_init(&batch, 64u);
    onset = group(63u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 100u, 62u);
    assert(ric_rings_note_group_batch_push(&batch, &onset));
    assert(batch.count == 1u && batch.groups[0].sample_offset == 63u);
    bad = onset;
    bad.sample_offset = 64u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));
    assert(batch.count == 1u && !batch.overflow);

    /* The uint16 block-length ceiling remains well-defined at its boundary. */
    ric_rings_note_group_batch_init(&batch, 65535u);
    onset.sample_offset = 65534u;
    assert(ric_rings_note_group_batch_push(&batch, &onset));
    bad = onset;
    bad.sample_offset = 65535u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));
    assert(batch.count == 1u && !batch.overflow);

    /* Unrepresentable and zero-sized blocks fail closed without staging. */
    ric_rings_note_group_batch_init(&batch, 65536u);
    assert(batch.block_samples == 0u);
    assert(!ric_rings_note_group_batch_push(&batch, &onset));
    assert(batch.count == 0u && !batch.overflow);
    ric_rings_note_group_batch_init(&batch, 0u);
    assert(!ric_rings_note_group_batch_push(&batch, &onset));
    assert(batch.count == 0u && !batch.overflow);

    /* Only a singleton sequencer owner can be retuned without velocity. */
    ric_rings_note_group_batch_init(&batch, 64u);
    ric_rings_note_group_t pitch = group(12u, RIC_RINGS_NOTE_PITCH,
        RIC_RINGS_NOTE_SOURCE_SEQUENCER, 0u, 60u);
    assert(!ric_rings_note_group_valid(&pitch, 64u));
    pitch.note_count = 1u;
    assert(ric_rings_note_group_batch_push(&batch, &pitch));
    bad = pitch; bad.source = RIC_RINGS_NOTE_SOURCE_MIDI;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));
    bad = pitch; bad.velocity = 1u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));
    bad = pitch; bad.owner_id = 0u;
    assert(!ric_rings_note_group_batch_push(&batch, &bad));
    assert(batch.count == 1u && batch.groups[0].kind == RIC_RINGS_NOTE_PITCH);

    puts("Rings grouped note-event batch tests passed");
    return 0;
}
