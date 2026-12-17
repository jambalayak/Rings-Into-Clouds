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
    {
        /* At one sample, a latched NUDGE is applied before its ratchet
         * repeat; gate release remains first and the boundary remains last. */
        {
            const ric_seq_walk_step_t same[] = {
                {100u, 25u, RIC_SEQ_WALK_NONE, 7u, 8u, 4u, 1u}
            };
            assert(ric_seq_segment_walk(same, 1u, 0u, 50u,
                                        RIC_SEQ_WALK_NO_GATE, &r));
            assert(r.count == 2u);
            expect(&r, 0u, 25u, RIC_SEQ_WALK_NUDGE_LATE, 7u);
            expect(&r, 1u, 25u, RIC_SEQ_WALK_RATCHET, 7u);
        }
        /* x1 is the legacy non-ratcheted step and is valid input. */
        {
            const ric_seq_walk_step_t single[] = {
                {64u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 4u, 5u, 1u, 0u}
            };
            assert(ric_seq_segment_walk(single, 1u, 0u, 32u,
                                        RIC_SEQ_WALK_NO_GATE, &r));
            assert(r.count == 0u);
        }
        /* A single block crosses three steps. Every ratchet from the first
         * two steps and the first threshold of the third must be retained. */
        const ric_seq_walk_step_t crossed[] = {
            {100u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 1u, 2u, 4u, 1u},
            {100u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 2u, 3u, 4u, 1u},
            {100u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 3u, 4u, 4u, 1u}
        };
        static const uint16_t ratchet_at[] = {25u, 50u, 75u, 125u, 150u, 175u, 225u};
        uint32_t i, seen = 0u;
        assert(ric_seq_segment_walk(crossed, 3u, 0u, 250u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        for (i = 0u; i < r.count; ++i) {
            if (r.events[i].kind == RIC_SEQ_WALK_RATCHET) {
                assert(seen < sizeof ratchet_at / sizeof ratchet_at[0]);
                assert(r.events[i].sample_offset == ratchet_at[seen]);
                assert(r.events[i].ordinal == (uint8_t)((seen % 3u) + 1u));
                ++seen;
            }
        }
        assert(seen == sizeof ratchet_at / sizeof ratchet_at[0]);
        /* A threshold already passed at block entry is not replayed; later
         * thresholds remain at their exact offsets. */
        {
            const ric_seq_walk_step_t partial[] = {
                {100u, RIC_SEQ_WALK_NONE, RIC_SEQ_WALK_NONE, 8u, 9u, 4u, 1u}
            };
            assert(ric_seq_segment_walk(partial, 1u, 30u, 40u,
                                        RIC_SEQ_WALK_NO_GATE, &r));
            assert(r.count == 1u);
            expect(&r, 0u, 20u, RIC_SEQ_WALK_RATCHET, 8u);
            assert(r.events[0].ordinal == 2u);
        }
    }
    {
        /* At a shared sample, drain the prior step's due events, then its
         * boundary, then the new step's zero-offset events. */
        const ric_seq_walk_step_t adjacent[] = {
            {10u, 10u, 10u, 2u, 3u, 0u, 0u},
            {10u, 0u, 0u, 3u, 4u, 0u, 0u}
        };
        assert(ric_seq_segment_walk(adjacent, 2u, 0u, 15u, 10u, &r));
        assert(r.count == 6u);
        expect(&r, 0u, 10u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 10u, RIC_SEQ_WALK_NUDGE_LATE, 2u);
        expect(&r, 2u, 10u, RIC_SEQ_WALK_NUDGE_EARLY, 3u);
        expect(&r, 3u, 10u, RIC_SEQ_WALK_STEP_BOUNDARY, 2u);
        expect(&r, 4u, 10u, RIC_SEQ_WALK_NUDGE_LATE, 3u);
        expect(&r, 5u, 10u, RIC_SEQ_WALK_NUDGE_EARLY, 4u);
    }
    {
        /* The gate is discovered last here, but must precede all other
         * events at its sample. Other coincident events retain discovery
         * order so the previous step's boundary separates adjacent steps. */
        ric_seq_walk_clear(&r);
        assert(ric_seq_walk_push(&r, 12u, 32u, RIC_SEQ_WALK_NUDGE_LATE, 4u, 0u));
        assert(ric_seq_walk_push(&r, 12u, 32u, RIC_SEQ_WALK_NUDGE_EARLY, 5u, 0u));
        assert(ric_seq_walk_push(&r, 12u, 32u, RIC_SEQ_WALK_RATCHET, 4u, 1u));
        assert(ric_seq_walk_push(&r, 12u, 32u, RIC_SEQ_WALK_STEP_BOUNDARY, 4u, 0u));
        assert(ric_seq_walk_push(&r, 12u, 32u, RIC_SEQ_WALK_GATE_RELEASE, 0u, 0u));
        assert(r.count == 5u);
        expect(&r, 0u, 12u, RIC_SEQ_WALK_GATE_RELEASE, 0u);
        expect(&r, 1u, 12u, RIC_SEQ_WALK_NUDGE_LATE, 4u);
        expect(&r, 2u, 12u, RIC_SEQ_WALK_NUDGE_EARLY, 5u);
        expect(&r, 3u, 12u, RIC_SEQ_WALK_RATCHET, 4u);
        expect(&r, 4u, 12u, RIC_SEQ_WALK_STEP_BOUNDARY, 4u);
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

    /* A note beginning partway through the block owns only the samples
     * after its onset. Its release joins the same chronological event list. */
    {
        uint32_t remaining = 99u;
        const ric_seq_walk_step_t step[] = {
            {100u, 37u, RIC_SEQ_WALK_NONE, 2u, 3u, 0u, 0u}
        };
        assert(ric_seq_segment_walk(step, 1u, 0u, 64u,
                                    RIC_SEQ_WALK_NO_GATE, &r));
        assert(ric_seq_walk_add_gate_after_onset(&r, 20u, 17u, 64u,
                                                 2u, &remaining));
        assert(remaining == 0u && r.count == 2u);
        expect(&r, 0u, 37u, RIC_SEQ_WALK_GATE_RELEASE, 2u);
        expect(&r, 1u, 37u, RIC_SEQ_WALK_NUDGE_LATE, 2u);
        /* Exact block-end expiry is carried as zero; no event is emitted. */
        assert(ric_seq_walk_add_gate_after_onset(&r, 20u, 44u, 64u,
                                                 2u, &remaining));
        assert(remaining == 0u && r.count == 2u);
        /* A longer gate carries the exact real-sample remainder. */
        assert(ric_seq_walk_add_gate_after_onset(&r, 20u, 60u, 64u,
                                                 2u, &remaining));
        assert(remaining == 16u && r.count == 2u);
        assert(!ric_seq_walk_add_gate_after_onset(&r, 64u, 1u, 64u,
                                                  2u, &remaining));
    }
    return 0;
}
