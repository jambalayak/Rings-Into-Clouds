#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/rings_note_group_sink.h"

typedef struct {
    uint32_t calls;
    uint32_t notes;
    uint8_t last_kind;
    uint8_t last_source;
} legacy_log_t;

static void legacy_dispatch(void *context, const ric_rings_note_group_t *group)
{
    legacy_log_t *log = (legacy_log_t *)context;
    assert(log && group);
    log->calls++;
    log->notes += group->note_count;
    log->last_kind = group->kind;
    log->last_source = group->source;
}

static ric_rings_note_group_t make_group(uint8_t source, uint8_t note_count)
{
    ric_rings_note_group_t g = {
        3u, RIC_RINGS_NOTE_ON, source, note_count, 100u,
        {60u, 64u, 67u, 0u}
    };
    return g;
}

int main(void)
{
    ric_rings_event_transaction_t tx;
    legacy_log_t log = {0u, 0u, 0u, 0u};
    ric_rings_note_group_t g;
    uint32_t i;

    ric_rings_event_transaction_init(&tx, 32u);
    g = make_group(RIC_RINGS_NOTE_SOURCE_SEQUENCER, 3u);
    assert(ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    assert(log.calls == 1u && log.notes == 3u);
    assert(tx.sequencer.count == 1u);
    assert(tx.sequencer.groups[0].note_count == 3u);
    assert(tx.sequencer.groups[0].notes[0] == 60u &&
           tx.sequencer.groups[0].notes[1] == 64u &&
           tx.sequencer.groups[0].notes[2] == 67u);

    /* A rejected diagnostic group still reaches legacy audio exactly once. */
    g.notes[2] = g.notes[1];
    assert(!ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    assert(log.calls == 2u && log.notes == 6u);
    assert(tx.sequencer.overflow && tx.sequencer.count == 0u);

    /* A full lane cannot truncate the audible path or publish a prefix. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = make_group(RIC_RINGS_NOTE_SOURCE_SEQUENCER, 1u);
    for (i = 0u; i < RIC_RINGS_SEQ_GROUP_CAPACITY; ++i)
        assert(ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    assert(!ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    assert(tx.sequencer.overflow && tx.sequencer.count == 0u);
    assert(log.calls == RIC_RINGS_SEQ_GROUP_CAPACITY + 3u);

    /* All source lanes are selected by the group source, not caller guess. */
    ric_rings_event_transaction_init(&tx, 32u);
    g = make_group(RIC_RINGS_NOTE_SOURCE_KEYBOARD, 1u);
    assert(ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    g.source = RIC_RINGS_NOTE_SOURCE_MIDI;
    assert(ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    g.source = RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR;
    assert(ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    assert(tx.keyboard.count == 1u && tx.midi.count == 1u && tx.arp.count == 1u);
    assert(ric_rings_event_transaction_validate(&tx));
    assert(log.calls == RIC_RINGS_SEQ_GROUP_CAPACITY + 6u);

    /* Unknown source is not staged, but legacy dispatch remains intact. */
    g.source = 99u;
    assert(!ric_rings_note_group_sink_emit(&tx, &g, legacy_dispatch, &log));
    assert(log.calls == RIC_RINGS_SEQ_GROUP_CAPACITY + 7u);
    puts("single-pass note-group sink: PASS");
    return 0;
}
