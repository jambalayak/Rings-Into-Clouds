#include <assert.h>
#include <stdint.h>
#include "rings_seq_segment_walker.h"

static void expect(const ric_seq_walk_result_t *r, uint32_t i,
                   uint32_t at, uint32_t kind, uint32_t step)
{
    assert(i < r->count);
    assert(r->events[i].sample_offset == at);
    assert(r->events[i].kind == kind);
    assert(r->events[i].step_index == step);
}

int main(void)
{
    ric_seq_walk_result_t r;
    const ric_seq_walk_step_t one[] = {{100u, 30u, 80u, 5u, 6u, 0u, 0u}};
    assert(ric_seq_segment_walk(one, 1u, 0u, 100u,
                                RIC_SEQ_WALK_NO_GATE, &r));
    assert(r.count == 2u);
    expect(&r, 0u, 30u, RIC_SEQ_WALK_NUDGE_LATE, 5u);
    expect(&r, 1u, 80u, RIC_SEQ_WALK_NUDGE_EARLY, 6u);

    /* The early NUDGE belongs to the actual next pattern step, including wrap. */
    {
        const ric_seq_walk_step_t wrap[] = {{64u, 0u, 0u, 7u, 0u, 0u, 0u}};
        assert(ric_seq_segment_walk(wrap, 1u, 0u, 32u, 0u, &r));
        assert(r.count == 3u);
        expect(&r, 0u, 0u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 0u, RIC_SEQ_WALK_NUDGE_LATE, 7u);
        expect(&r, 2u, 0u, RIC_SEQ_WALK_NUDGE_EARLY, 0u);
    }
    {
        const ric_seq_walk_step_t x[] = {
            {20u, 20u, RIC_SEQ_WALK_NONE, 3u, 4u, 0u, 0u},
            {30u, 0u, RIC_SEQ_WALK_NONE, 4u, 5u, 0u, 0u}
        };
        assert(ric_seq_segment_walk(x, 2u, 10u, 25u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        assert(r.count == 3u);
        expect(&r, 0u, 10u, RIC_SEQ_WALK_NUDGE_LATE, 3u);
        expect(&r, 1u, 10u, RIC_SEQ_WALK_STEP_BOUNDARY, 3u);
        expect(&r, 2u, 10u, RIC_SEQ_WALK_NUDGE_LATE, 4u);
    }
    {
        const ric_seq_walk_step_t x[] = {
            {20u, RIC_SEQ_WALK_NONE, 15u, 11u, 12u, 0u, 0u},
            {30u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 12u, 13u, 0u, 0u}
        };
        assert(ric_seq_segment_walk(x, 2u, 0u, 18u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        assert(r.count == 1u);
        expect(&r, 0u, 15u, RIC_SEQ_WALK_NUDGE_EARLY, 12u);
    }
    {
        const ric_seq_walk_step_t x[] = {{80u, 5u, RIC_SEQ_WALK_NONE, 9u, 10u, 0u, 0u}};
        assert(ric_seq_segment_walk(x, 1u, 12u, 16u, 16u, &r));
        assert(r.count == 1u);
        expect(&r, 0u, 0u, RIC_SEQ_WALK_NUDGE_LATE, 9u);
    }
    {
        const ric_seq_walk_step_t x[] = {
            {20u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 2u, 3u, 0u, 0u},
            {30u, 0u, RIC_SEQ_WALK_NONE, 3u, 4u, 0u, 0u}
        };
        assert(ric_seq_segment_walk(x, 2u, 10u, 25u, 7u, &r));
        assert(r.count == 3u);
        expect(&r, 0u, 7u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 10u, RIC_SEQ_WALK_STEP_BOUNDARY, 2u);
        expect(&r, 2u, 10u, RIC_SEQ_WALK_NUDGE_LATE, 3u);
    }
    {
        uint32_t at = 99u;
        const ric_seq_walk_step_t x[] = {{100u, 25u, RIC_SEQ_WALK_NONE, 6u, 7u, 0u, 0u}};
        assert(ric_seq_segment_walk(x, 1u, 0u, 90u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        assert(ric_seq_ratchet_due_offset(100u, 0u, 90u, 4u, 3u,
                                          0u, 90u, &at));
        assert(at == 25u);
        assert(ric_seq_walk_add_final_ratchet(&r, 100u, 0u, 90u, 4u,
                                               3u, 0u, 90u, 6u, 1u));
        assert(r.count == 2u);
        expect(&r, 0u, 25u, RIC_SEQ_WALK_NUDGE_LATE, 6u);
        expect(&r, 1u, 25u, RIC_SEQ_WALK_RATCHET, 6u);
        assert(ric_seq_ratchet_due_offset(100u, 30u, 80u, 4u, 3u,
                                          12u, 62u, &at));
        assert(at == 12u);
        assert(ric_seq_ratchet_due_offset(100u, 30u, 80u, 4u, 2u,
                                          12u, 62u, &at));
        assert(at == 32u);
        assert(!ric_seq_ratchet_due_offset(100u, 0u, 90u, 4u, 0u,
                                           0u, 100u, &at));
        assert(!ric_seq_ratchet_due_offset(100u, 0u, 25u, 4u, 3u,
                                           0u, 25u, &at));
    }
    /* A segment with no converted phase can still contain events that
     * were already due at its start (e.g. a threshold deferred at a boundary). */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 0u;
        const ric_seq_walk_step_t steps[] = {
            {100u, 20u, 30u, 4u, 5u, 0u, 0u}
        };
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            0u, 24000u, 0u, 20u, 40u, 64u, 0u));
        assert(ric_seq_segment_walk_external(steps, 1u, 30u, &segment,
            0u, &r));
        assert(r.count == 3u);
        expect(&r, 0u, 20u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 20u, RIC_SEQ_WALK_NUDGE_LATE, 4u);
        expect(&r, 2u, 20u, RIC_SEQ_WALK_NUDGE_EARLY, 5u);
    }
    /* External-clock phase thresholds are mapped through the captured
     * fractional cursor to real block-relative sample offsets. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 12000u;
        const ric_seq_walk_step_t steps[] = {
            {240u, 120u, RIC_SEQ_WALK_NONE, 2u, 3u, 0u, 0u}
        };
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 8u, 40u, 64u, 0u));
        assert(ric_seq_segment_walk_external(steps, 1u, 0u, &segment,
            60u, &r));
        assert(r.count == 2u);
        expect(&r, 0u, 16u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 24u, RIC_SEQ_WALK_NUDGE_LATE, 2u);
        /* A zero-width physical segment can still carry grid phase; all
         * crossings map to the segment's one physical sample. */
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 40u, 40u, 64u, 1u));
        assert(ric_seq_segment_walk_external(steps, 1u, 0u, &segment,
            30u, &r));
        assert(r.count == 2u);
        expect(&r, 0u, 40u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 40u, RIC_SEQ_WALK_NUDGE_LATE, 2u);
    }
    /* Every ratchet crossing is planned, including repeats in multiple
     * steps of one block. Step boundaries and ratchets retain chronology. */
    {
        const ric_seq_walk_step_t steps[] = {
            {20u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 2u, 3u, 4u, 1u},
            {30u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 3u, 4u, 3u, 1u}
        };
        assert(ric_seq_segment_walk(steps, 2u, 0u, 45u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        assert(r.count == 6u);
        expect(&r, 0u, 5u, RIC_SEQ_WALK_RATCHET, 2u);
        assert(r.events[0].ordinal == 1u);
        expect(&r, 1u, 10u, RIC_SEQ_WALK_RATCHET, 2u);
        assert(r.events[1].ordinal == 2u);
        expect(&r, 2u, 15u, RIC_SEQ_WALK_RATCHET, 2u);
        assert(r.events[2].ordinal == 3u);
        expect(&r, 3u, 20u, RIC_SEQ_WALK_STEP_BOUNDARY, 2u);
        expect(&r, 4u, 30u, RIC_SEQ_WALK_RATCHET, 3u);
        assert(r.events[4].ordinal == 1u);
        expect(&r, 5u, 40u, RIC_SEQ_WALK_RATCHET, 3u);
        assert(r.events[5].ordinal == 2u);
    }
    /* A repeat already due at the start of a continuation segment is emitted
     * at sample zero; later repeats retain their exact offsets. */
    {
        const ric_seq_walk_step_t step[] = {
            {100u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 8u, 9u, 4u, 1u}
        };
        assert(ric_seq_segment_walk(step, 1u, 25u, 40u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        assert(r.count == 2u);
        expect(&r, 0u, 0u, RIC_SEQ_WALK_RATCHET, 8u);
        assert(r.events[0].ordinal == 1u);
        expect(&r, 1u, 25u, RIC_SEQ_WALK_RATCHET, 8u);
        assert(r.events[1].ordinal == 2u);
    }
    /* Invalid ratchet metadata must fail closed rather than silently
     * skipping an impossible repeat schedule. */
    {
        const ric_seq_walk_step_t bad_hits[] = {
            {20u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 1u, 2u, 5u, 1u}
        };
        const ric_seq_walk_step_t bad_next[] = {
            {20u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 1u, 2u, 4u, 5u}
        };
        assert(!ric_seq_segment_walk(bad_hits, 1u, 0u, 10u,
                                     RIC_SEQ_WALK_NO_GATE, &r));
        assert(!r.count && r.overflow);
        assert(!ric_seq_segment_walk(bad_next, 1u, 0u, 10u,
                                     RIC_SEQ_WALK_NO_GATE, &r));
        assert(!r.count && r.overflow);
    }
    /* External zero-phase segments preserve a deferred ratchet at their
     * physical start and still reject T2 elsewhere as clock-only. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 0u;
        const ric_seq_walk_step_t step[] = {
            {100u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 4u, 5u, 4u, 1u}
        };
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            0u, 24000u, 0u, 12u, 20u, 64u, 0u));
        assert(ric_seq_segment_walk_external(step, 1u, 50u, &segment,
            RIC_SEQ_WALK_NO_GATE, &r));
        assert(r.count == 2u);
        expect(&r, 0u, 12u, RIC_SEQ_WALK_RATCHET, 4u);
        assert(r.events[0].ordinal == 1u);
        expect(&r, 1u, 12u, RIC_SEQ_WALK_RATCHET, 4u);
        assert(r.events[1].ordinal == 2u);
    }
    {
        const ric_seq_walk_step_t bad[] = {{8u, 0u, 0u, 0u, 1u, 0u, 0u}};
        assert(!ric_seq_segment_walk(bad, 1u, 8u, 4u,
                                     RIC_SEQ_WALK_NO_GATE, &r));
        assert(!r.count);
        assert(!ric_seq_segment_walk(bad, 1u, 0u, 0u,
                                     RIC_SEQ_WALK_NO_GATE, &r));
        assert(!ric_seq_segment_walk(bad, 1u, 0u, 16u,
                                     RIC_SEQ_WALK_NO_GATE, &r));
        assert(!r.count && r.overflow);
    }
    return 0;
}
