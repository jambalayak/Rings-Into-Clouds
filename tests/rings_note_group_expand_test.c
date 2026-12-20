#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "firmware/src/rings_note_group_expand.h"

static ric_rings_note_group_t group(uint16_t offset, uint16_t owner,
                                    uint8_t kind, uint8_t source,
                                    uint8_t velocity, uint8_t note) {
    ric_rings_note_group_t g;
    memset(&g, 0, sizeof(g));
    g.sample_offset = offset;
    g.owner_id = owner;
    g.kind = kind;
    g.source = source;
    g.note_count = 1;
    g.velocity = velocity;
    g.notes[0] = note;
    return g;
}

static void test_overlapping_pitch_ownership(void) {
    ric_rings_note_group_batch_t groups;
    ric_rings_note_ownership_t ownership;
    ric_rings_note_event_batch_t output;

    ric_rings_note_group_batch_init(&groups, 32);
    ric_rings_note_ownership_init(&ownership);
    ric_rings_note_event_batch_init(&output, 32);

    ric_rings_note_group_t g = group(2, 17, RIC_RINGS_NOTE_ON,
        RIC_RINGS_NOTE_SOURCE_MIDI, 100, 60);
    assert(ric_rings_note_group_batch_push(&groups, &g));
    g = group(4, 3, RIC_RINGS_NOTE_ON,
        RIC_RINGS_NOTE_SOURCE_KEYBOARD, 90, 60);
    assert(ric_rings_note_group_batch_push(&groups, &g));
    g = group(8, 17, RIC_RINGS_NOTE_OFF,
        RIC_RINGS_NOTE_SOURCE_MIDI, 0, 60);
    assert(ric_rings_note_group_batch_push(&groups, &g));
    g = group(12, 3, RIC_RINGS_NOTE_OFF,
        RIC_RINGS_NOTE_SOURCE_KEYBOARD, 0, 60);
    assert(ric_rings_note_group_batch_push(&groups, &g));

    assert(ric_rings_note_group_expand(&groups, &ownership, &output));
    assert(output.count == 2);
    assert(output.events[0].kind == RIC_RINGS_NOTE_ON);
    assert(output.events[0].sample_offset == 2);
    assert(output.events[1].kind == RIC_RINGS_NOTE_OFF);
    assert(output.events[1].sample_offset == 12);
    assert(ownership.count == 0);
}

static void test_retrigger_is_explicit(void) {
    ric_rings_note_group_batch_t groups;
    ric_rings_note_ownership_t ownership;
    ric_rings_note_event_batch_t output;
    ric_rings_note_group_batch_init(&groups, 16);
    ric_rings_note_ownership_init(&ownership);
    ric_rings_note_event_batch_init(&output, 16);

    ric_rings_note_group_t g = group(1, 22, RIC_RINGS_NOTE_ON,
        RIC_RINGS_NOTE_SOURCE_SEQUENCER, 80, 64);
    assert(ric_rings_note_group_batch_push(&groups, &g));
    g = group(7, 22, RIC_RINGS_NOTE_RETRIGGER,
        RIC_RINGS_NOTE_SOURCE_SEQUENCER, 110, 64);
    assert(ric_rings_note_group_batch_push(&groups, &g));
    assert(ric_rings_note_group_expand(&groups, &ownership, &output));
    assert(output.count == 2);
    assert(output.events[0].kind == RIC_RINGS_NOTE_ON);
    assert(output.events[1].kind == RIC_RINGS_NOTE_ON);
    assert(output.events[1].velocity == 110);
    assert(ownership.count == 1);
}

static void test_unowned_retrigger_is_rejected_atomically(void) {
    ric_rings_note_group_batch_t groups;
    ric_rings_note_ownership_t ownership, before_ownership;
    ric_rings_note_event_batch_t output, before_output;
    ric_rings_note_group_batch_init(&groups, 16);
    ric_rings_note_ownership_init(&ownership);
    ric_rings_note_event_batch_init(&output, 16);

    /* A retrigger cannot silently become a first NOTE_ON. */
    ric_rings_note_group_t g = group(5, 31, RIC_RINGS_NOTE_RETRIGGER,
        RIC_RINGS_NOTE_SOURCE_MIDI, 100, 67);
    assert(ric_rings_note_group_batch_push(&groups, &g));
    before_ownership = ownership;
    before_output = output;
    assert(!ric_rings_note_group_expand(&groups, &ownership, &output));
    assert(memcmp(&ownership, &before_ownership, sizeof(ownership)) == 0);
    assert(memcmp(&output, &before_output, sizeof(output)) == 0);
}

static void test_overflow_is_atomic(void) {
    ric_rings_note_group_batch_t groups;
    ric_rings_note_ownership_t ownership, before_ownership;
    ric_rings_note_event_batch_t output, before_output;
    ric_rings_note_group_batch_init(&groups, 16);
    ric_rings_note_ownership_init(&ownership);
    ric_rings_note_event_batch_init(&output, 16);
    output.count = RIC_RINGS_NOTE_EVENT_CAPACITY - 1;
    memset(output.events, 0x5a, sizeof(output.events));
    ric_rings_note_group_t g;
    memset(&g, 0, sizeof(g));
    g.sample_offset = 3;
    g.owner_id = 9;
    g.kind = RIC_RINGS_NOTE_ON;
    g.source = RIC_RINGS_NOTE_SOURCE_MIDI;
    g.note_count = 2;
    g.velocity = 100;
    g.notes[0] = 60;
    g.notes[1] = 67;
    assert(ric_rings_note_group_batch_push(&groups, &g));
    before_ownership = ownership;
    before_output = output;
    assert(!ric_rings_note_group_expand(&groups, &ownership, &output));
    assert(memcmp(&ownership, &before_ownership, sizeof(ownership)) == 0);
    assert(memcmp(&output, &before_output, sizeof(output)) == 0);
}

int main(void) {
    test_overlapping_pitch_ownership();
    test_retrigger_is_explicit();
    test_unowned_retrigger_is_rejected_atomically();
    test_overflow_is_atomic();
    puts("Rings note-group expansion tests passed");
    return 0;
}
