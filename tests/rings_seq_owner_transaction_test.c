#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_seq_owner_transaction.h"

static void expect_group(ric_rings_event_transaction_t *tx,
                         ric_rings_event_cursor_t *cursor,
                         uint8_t kind, uint16_t owner,
                         const uint8_t *notes, uint8_t count,
                         uint16_t offset)
{
    ric_rings_event_action_t action;
    uint8_t i;
    assert(ric_rings_event_transaction_next(tx, cursor, &action));
    assert(action.kind == RIC_RINGS_ACTION_NOTE_GROUP);
    assert(action.lane == RIC_RINGS_LANE_SEQUENCER);
    assert(action.sample_offset == offset);
    assert(action.group.kind == kind);
    assert(action.group.owner_id == owner);
    assert(action.group.note_count == count);
    for (i = 0u; i < count; ++i)
        assert(action.group.notes[i] == notes[i]);
}

int main(void)
{
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_seq_owner_state_t state;
    ric_rings_seq_owner_plan_t plan;
    const uint8_t first[] = {60u,64u,67u};
    const uint8_t slide[] = {64u,67u,71u};
    const uint8_t next[] = {55u,59u};
    uint32_t count;

    ric_rings_event_transaction_init(&tx, 32u);
    ric_rings_seq_owner_state_init(&state);

    /* New chord: one atomic NOTE_ON group, not three one-note groups. */
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_NOTE,
        7u, first, 3u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_apply(&state, RIC_RINGS_SEQ_TRANSITION_NOTE,
        7u, first, 3u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx, 3u, &plan, 96u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    expect_group(&tx, &cursor, RIC_RINGS_NOTE_ON, 7u, first, 3u, 3u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Slide: all new pitches ON as one group, then old-only pitches OFF. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_SLIDE,
        7u, slide, 3u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_apply(&state, RIC_RINGS_SEQ_TRANSITION_SLIDE,
        7u, slide, 3u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx, 9u, &plan, 100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    expect_group(&tx, &cursor, RIC_RINGS_NOTE_ON, 7u, slide, 3u, 9u);
    {
        const uint8_t old_only[] = {60u};
        expect_group(&tx, &cursor, RIC_RINGS_NOTE_OFF, 7u, old_only, 1u, 9u);
    }
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Ordinary change: OFF old chord, then ON new chord, each grouped. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_NOTE,
        8u, next, 2u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_apply(&state, RIC_RINGS_SEQ_TRANSITION_NOTE,
        8u, next, 2u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx, 11u, &plan, 90u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    expect_group(&tx, &cursor, RIC_RINGS_NOTE_OFF, 7u, slide, 3u, 11u);
    expect_group(&tx, &cursor, RIC_RINGS_NOTE_ON, 8u, next, 2u, 11u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Ratchet: retrigger the complete existing chord under its owner. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_RATCHET,
        8u, next, 2u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx, 14u, &plan, 100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    expect_group(&tx, &cursor, RIC_RINGS_NOTE_RETRIGGER, 8u, next, 2u, 14u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Tie: no event. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_TIE,
        0u, 0, 0u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(plan.count == 0u);
    assert(ric_rings_seq_owner_stage_plan(&tx, 15u, &plan, 100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Release: one OFF group containing the entire saved chord. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_RELEASE,
        0u, 0, 0u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx, 20u, &plan, 100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    expect_group(&tx, &cursor, RIC_RINGS_NOTE_OFF, 8u, next, 2u, 20u);
    assert(!ric_rings_event_transaction_next(&tx, &cursor, &action));

    /* Invalid later run must be rejected before any earlier run is staged. */
    ric_rings_event_transaction_init(&tx, 32u);
    plan.count = 2u;
    plan.ops[0] = (ric_rings_seq_owner_op_t){9u, RIC_RINGS_SEQ_OWNER_ON, 60u};
    plan.ops[1] = (ric_rings_seq_owner_op_t){9u, RIC_RINGS_SEQ_OWNER_ON, 60u};
    assert(!ric_rings_seq_owner_stage_plan(&tx, 0u, &plan, 100u));
    assert(tx.sequencer.count == 0u && tx.sequencer.overflow == 0u);

    /* Invalid operation and invalid block offset also leave the lane untouched. */
    plan.count = 1u;
    plan.ops[0] = (ric_rings_seq_owner_op_t){9u, 99u, 60u};
    assert(!ric_rings_seq_owner_stage_plan(&tx, 0u, &plan, 100u));
    plan.ops[0] = (ric_rings_seq_owner_op_t){9u, RIC_RINGS_SEQ_OWNER_ON, 60u};
    assert(!ric_rings_seq_owner_stage_plan(&tx, 32u, &plan, 100u));
    assert(tx.sequencer.count == 0u && tx.sequencer.overflow == 0u);

    /* Every operation in a valid plan is consumed into grouped output. */
    ric_rings_event_transaction_init(&tx, 32u);
    assert(ric_rings_seq_owner_plan(&state, RIC_RINGS_SEQ_TRANSITION_RELEASE,
        0u, 0, 0u, &plan) == RIC_RINGS_SEQ_OWNER_OK);
    assert(ric_rings_seq_owner_stage_plan(&tx, 31u, &plan, 100u));
    assert(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    count = 0u;
    while (ric_rings_event_transaction_next(&tx, &cursor, &action))
        ++count;
    assert(count == 1u);

    puts("Rings sequencer owner transaction adapter: PASS");
    return 0;
}
