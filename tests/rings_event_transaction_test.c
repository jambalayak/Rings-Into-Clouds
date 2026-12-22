#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/rings_event_transaction.h"

static ric_rings_note_group_t group_owner(uint16_t offset, uint8_t kind,
                                          uint8_t source, uint16_t owner_id,
                                          uint8_t note)
{
    ric_rings_note_group_t g = {offset, owner_id, kind, source, 1u,
                                (uint8_t)(kind == RIC_RINGS_NOTE_OFF ? 0u : 100u),
                                {note, 0u, 0u, 0u}};
    return g;
}

static ric_rings_note_group_t group(uint16_t offset, uint8_t kind,
                                    uint8_t source, uint8_t note)
{
    return group_owner(offset, kind, source, (uint16_t)note + 1u, note);
}

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_note_group_t g;
    uint32_t i, total = 0u;

    assert(sizeof(ric_rings_note_group_t) == 12u);
    assert(sizeof(ric_rings_event_transaction_t) <= 4400u);

    ric_rings_event_transaction_init(&tx, 32u);
    g = group(4u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 60u);
    assert(ric_rings_event_push_keyboard(&tx, &g));
    g = group(4u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 60u);
    assert(ric_rings_event_push_midi(&tx, &g));
    ric_rings_event_request_release_all_at(&tx, 7u);
    g = group(8u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 64u);
    assert(ric_rings_event_push_sequencer(&tx, &g));
    g = group(8u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 64u);
    assert(ric_rings_event_push_arp(&tx, &g));
    assert(ric_rings_event_push_strum(&tx, 8u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_transaction_validate(&tx));

    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_KEYBOARD && action.sample_offset == 4u);
    assert(action.group.owner_id == 61u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_MIDI && action.sample_offset == 4u);
    assert(action.group.owner_id == 61u); /* IDs are source-lane local. */
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_RELEASE_ALL && action.sample_offset == 7u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_SEQUENCER && action.sample_offset == 8u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.lane == RIC_RINGS_LANE_ARP && action.sample_offset == 8u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_STRUM && action.sample_offset == 8u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Multiple CC120 events in one block retain their own sample/FIFO positions. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group(2u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 48u);
    assert(ric_rings_event_push_midi(&tx, &g));
    ric_rings_event_request_release_all_at(&tx, 4u);
    g = group(5u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 50u);
    assert(ric_rings_event_push_midi(&tx, &g));
    ric_rings_event_request_release_all_at(&tx, 6u);
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP && action.sample_offset == 2u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_RELEASE_ALL && action.sample_offset == 4u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP && action.sample_offset == 5u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_RELEASE_ALL && action.sample_offset == 6u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Equal-offset MIDI note, channel release, and CC120 preserve FIFO order
     * even though their storage is split across separate transaction arrays. */
    {
        uint8_t owners[RIC_RINGS_MIDI_OWNER_MASK_BYTES] = {0};
        ric_rings_midi_bulk_release_t bulk;
        ric_rings_midi_owner_mask_set(owners, 60u);
        ric_rings_event_transaction_init(&tx, 32u);
        assert(ric_rings_midi_bulk_release_build(&bulk, 32u, 9u, 2u, owners));
        assert(ric_rings_event_push_midi_bulk_release(&tx, &bulk));
        g = group(9u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 61u);
        assert(ric_rings_event_push_midi(&tx, &g));
        ric_rings_event_request_release_all_at(&tx, 9u);
        assert(ric_rings_event_transaction_validate(&tx));
        ric_rings_event_cursor_init(&tx, &cursor);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.kind == RIC_RINGS_ACTION_MIDI_RELEASE_MASK &&
               action.sample_offset == 9u && action.midi_bulk.channel == 2u);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP &&
               action.sample_offset == 9u && action.group.notes[0] == 61u);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.kind == RIC_RINGS_ACTION_RELEASE_ALL &&
               action.sample_offset == 9u);
        assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

        ric_rings_event_transaction_init(&tx, 32u);
        g = group(11u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 62u);
        assert(ric_rings_event_push_midi(&tx, &g));
        assert(ric_rings_midi_bulk_release_build(&bulk, 32u, 11u, 2u, owners));
        assert(ric_rings_event_push_midi_bulk_release(&tx, &bulk));
        assert(ric_rings_event_transaction_validate(&tx));
        ric_rings_event_cursor_init(&tx, &cursor);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP);
        assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
        assert(action.kind == RIC_RINGS_ACTION_MIDI_RELEASE_MASK);
        assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));
    }

    /* Fill every source lane to its independently audited maximum. */
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < RIC_RINGS_NOTE_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_MIDI, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_midi(&tx, &g));
    }
    for (i = 0u; i < RIC_RINGS_KEYBOARD_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_KEYBOARD, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_keyboard(&tx, &g));
    }
    for (i = 0u; i < RIC_RINGS_SEQ_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_SEQUENCER, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_sequencer(&tx, &g));
    }
    for (i = 0u; i < RIC_RINGS_ARP_GROUP_CAPACITY; ++i) {
        g = group((uint16_t)(i % 32u), RIC_RINGS_NOTE_ON,
                  RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, (uint8_t)(i % 128u));
        assert(ric_rings_event_push_arp(&tx, &g));
    }
    assert(ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_push_strum(&tx, 31u, RIC_RINGS_STRUM_T3));
    assert(ric_rings_event_transaction_validate(&tx));
    total = tx.midi.count + tx.keyboard.count + tx.sequencer.count + tx.arp.count;
    assert(total == 214u);
    ric_rings_event_cursor_init(&tx, &cursor);
    while (ric_rings_event_transaction_next(&tx, &cursor, &action))
        ;
    assert(cursor.midi == 128u && cursor.keyboard == 27u &&
           cursor.sequencer == 45u && cursor.arp == 14u && cursor.strum == 2u);

    /* Overflow or malformed input poisons the complete transaction. */
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < RIC_RINGS_SEQ_GROUP_CAPACITY; ++i) {
        g = group(0u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 60u);
        assert(ric_rings_event_push_sequencer(&tx, &g));
    }
    assert(!ric_rings_event_push_sequencer(&tx, &g));
    assert(tx.sequencer.overflow && tx.sequencer.count == 0u);
    assert(!ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    ric_rings_event_transaction_init(&tx, 32u);
    g = group(0u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 60u);
    g.note_count = 5u;
    assert(!ric_rings_event_push_keyboard(&tx, &g));
    assert(tx.keyboard.overflow && !ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T2));
    assert(!ric_rings_event_push_strum(&tx, 0u, RIC_RINGS_STRUM_T1));
    assert(tx.strum.overflow && !ric_rings_event_transaction_validate(&tx));

    /* Validation must defend against callers mutating public lane storage. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group(4u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 60u);
    assert(ric_rings_event_push_keyboard(&tx, &g));
    g = group(8u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 61u);
    assert(ric_rings_event_push_keyboard(&tx, &g));
    tx.keyboard.groups[1].sample_offset = 2u;
    assert(!ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_event_push_strum(&tx, 4u, RIC_RINGS_STRUM_T1));
    tx.strum.events[0].reserved = 1u;
    assert(!ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_event_push_strum(&tx, 8u, RIC_RINGS_STRUM_T1));
    assert(ric_rings_event_push_strum(&tx, 4u, RIC_RINGS_STRUM_T2));
    tx.strum.events[0].sample_offset = 12u;
    assert(!ric_rings_event_transaction_validate(&tx));

    /* Zero owner IDs are invalid; RETRIGGER is explicit and carries identity. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group_owner(2u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 0u, 60u);
    assert(!ric_rings_event_push_midi(&tx, &g));
    assert(tx.midi.overflow && !ric_rings_event_transaction_validate(&tx));

    ric_rings_event_transaction_init(&tx, 32u);
    g = group_owner(3u, RIC_RINGS_NOTE_RETRIGGER,
                    RIC_RINGS_NOTE_SOURCE_SEQUENCER, 0x2345u, 67u);
    assert(ric_rings_event_push_sequencer(&tx, &g));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.group.kind == RIC_RINGS_NOTE_RETRIGGER);
    assert(action.group.owner_id == 0x2345u);

    /* All tones in an ARP chord share one stable owner through release. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group_owner(0u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
                    0x1111u, 60u);
    g.note_count = 4u;
    g.notes[1] = 64u; g.notes[2] = 67u; g.notes[3] = 71u;
    assert(ric_rings_event_push_arp(&tx, &g));
    g = group_owner(12u, RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
                    0x1111u, 60u);
    g.note_count = 4u;
    g.notes[1] = 64u; g.notes[2] = 67u; g.notes[3] = 71u;
    assert(ric_rings_event_push_arp(&tx, &g));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.group.owner_id == 0x1111u && action.group.note_count == 4u);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.group.kind == RIC_RINGS_NOTE_OFF &&
           action.group.owner_id == 0x1111u && action.group.notes[3] == 71u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* A malformed lane block size is normalized before release-only validation. */
    ric_rings_event_transaction_init(&tx, 32u);
    tx.sequencer.block_samples = 31u;
    assert(!ric_rings_event_transaction_validate(&tx));
    ric_rings_event_transaction_fail_closed(&tx);
    assert(ric_rings_event_transaction_validate(&tx));
    assert(tx.release_all && tx.sequencer.block_samples == 32u);

    /* A producer overflow discards every lane and yields only RELEASE_ALL. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group(4u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 60u);
    assert(ric_rings_event_push_midi(&tx, &g));
    for (i = 0u; i < RIC_RINGS_SEQ_GROUP_CAPACITY + 1u; ++i) {
        g = group(8u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER, 61u);
        (void)ric_rings_event_push_sequencer(&tx, &g);
    }
    assert(!ric_rings_event_transaction_validate(&tx));
    ric_rings_event_transaction_fail_closed(&tx);
    assert(ric_rings_event_transaction_validate(&tx));
    assert(tx.release_all && tx.midi.count == 0u && tx.sequencer.count == 0u);
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(ric_rings_event_transaction_next(&tx, &cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_RELEASE_ALL);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));
    /* Fail-closed is terminal for this block: late producer writes cannot
     * turn a release-only recovery transaction back into a partial note set. */
    g = group(1u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 67u);
    assert(!ric_rings_event_push_midi(&tx, &g));
    assert(!ric_rings_event_push_keyboard(&tx, &g));
    assert(!ric_rings_event_push_strum(&tx, 1u, RIC_RINGS_STRUM_T1));
    ric_rings_event_request_release_all_at(&tx, 2u);
    ric_rings_event_request_release_all(&tx);
    assert(ric_rings_event_transaction_validate(&tx));
    assert(tx.midi.count == 0u && tx.keyboard.count == 0u &&
           tx.release_all_count == 0u && tx.strum.count == 0u);
    /* Starting the next audio block explicitly resets the terminal seal. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = group(0u, RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_MIDI, 69u);
    assert(ric_rings_event_push_midi(&tx, &g));
    assert(ric_rings_event_transaction_validate(&tx));

    printf("transaction: bytes=%u note_groups=%u strums=%u\\n",
           (unsigned)sizeof(ric_rings_event_transaction_t), total,
           RIC_RINGS_STRUM_CAPACITY);
    return 0;
}
