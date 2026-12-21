#include <assert.h>
#include <stdint.h>
#include "../firmware/src/rings_seq_sample_offset.h"

int main(void)
{
    uint32_t at = 99u;
    /* Ordinary threshold, exact block start and exact block end. */
    assert(ric_seq_internal_threshold_offset(100u, 64u, 117u, &at));
    assert(at == 17u);
    assert(ric_seq_internal_threshold_offset(100u, 64u, 100u, &at));
    assert(at == 0u);
    assert(ric_seq_internal_threshold_offset(100u, 64u, 164u, &at));
    assert(at == 64u);

    /* A threshold outside this block must not modify the result. */
    at = 77u;
    assert(!ric_seq_internal_threshold_offset(100u, 64u, 165u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_threshold_offset(100u, 64u, 99u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_threshold_offset(100u, 64u, 117u, 0));
    assert(ric_seq_internal_threshold_offset(200u, 64u, 210u, &at));
    assert(at == 10u);

    /* Elapsed form, including a multi-threshold block. */
    assert(ric_seq_internal_elapsed_offset(500u, 620u, 530u, &at));
    assert(at == 30u);
    assert(ric_seq_internal_elapsed_offset(500u, 620u, 620u, &at));
    assert(at == 120u);
    assert(!ric_seq_internal_elapsed_offset(620u, 500u, 530u, &at));

    /* Segment offsets accumulate across step rollovers. The segment end is
     * exclusive, so a boundary exactly at the block end is deferred. */
    assert(ric_seq_internal_segment_offset(0u, 20u, 10u, 50u, 64u, &at));
    assert(at == 60u);
    assert(ric_seq_internal_segment_offset(20u, 30u, 15u, 50u, 64u, &at));
    assert(at == 50u); /* overdue after a parameter/phase change: due now */
    at = 77u;
    assert(!ric_seq_internal_segment_offset(0u, 64u, 64u, 0u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_segment_offset(0u, 65u, 64u, 0u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_segment_offset(0u, 10u, 5u, 64u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_segment_offset(20u, 10u, 15u, 0u, 64u, &at));
    assert(at == 77u);

    /* NUDGE/TIME is clamped to the step end, but can fire on the boundary
     * sample if the audio block continues beyond that boundary. */
    assert(ric_seq_internal_due_offset(10u, 40u, 25u, 30u, 0u, 64u, &at));
    assert(at == 15u);
    assert(ric_seq_internal_due_offset(10u, 40u, 50u, 30u, 0u, 64u, &at));
    assert(at == 20u); /* threshold past step end: fire at boundary */
    assert(ric_seq_internal_due_offset(10u, 40u, 5u, 30u, 0u, 64u, &at));
    assert(at == 0u);  /* overdue threshold: fire at segment start */
    at = 77u;
    assert(!ric_seq_internal_due_offset(0u, 64u, 80u, 64u, 0u, 64u, &at));
    assert(at == 77u); /* exact audio-block end is deferred */
    assert(ric_seq_internal_due_offset(10u, 40u, 25u, 30u, 40u, 64u, &at));
    assert(at == 55u); /* cumulative offset after an earlier step */

    /* External-clock phase units map proportionally into physical samples.
     * A second segment accumulates its physical block offset; its end is
     * exclusive, and a zero-phase segment has no threshold progression. */
    assert(ric_seq_external_segment_offset(100u, 200u, 150u, 0u, 40u, 64u, &at));
    assert(at == 20u);
    assert(ric_seq_external_segment_offset(200u, 240u, 220u, 40u, 24u, 64u, &at));
    assert(at == 52u);
    at = 77u;
    assert(!ric_seq_external_segment_offset(100u, 200u, 200u, 0u, 40u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_external_segment_offset(100u, 100u, 101u, 0u, 40u, 64u, &at));
    assert(!ric_seq_external_segment_offset(100u, 100u, 100u, 0u, 0u, 64u, &at));
    assert(!ric_seq_external_segment_offset(100u, 200u, 150u, 40u, 25u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_external_segment_offset(200u, 100u, 150u, 0u, 40u, 64u, &at));

    /* Gate expiry is sample-positioned; exact block-end expiry is deferred. */
    {
        uint32_t remaining = 99u;
        assert(ric_seq_internal_gate_release_offset(17u, 64u, &at, &remaining));
        assert(at == 17u && remaining == 0u);
        assert(!ric_seq_internal_gate_release_offset(64u, 64u, &at, &remaining));
        assert(remaining == 0u);
        assert(ric_seq_internal_gate_release_offset(0u, 64u, &at, &remaining));
        assert(at == 0u && remaining == 0u);
        assert(!ric_seq_internal_gate_release_offset(100u, 64u, &at, &remaining));
        assert(remaining == 36u);
        assert(!ric_seq_internal_gate_release_offset(10u, 0u, &at, &remaining));
    }

    /* Unsigned wrap is not silently interpreted as a valid interval. */
    assert(!ric_seq_internal_threshold_offset(UINT32_MAX - 2u, 8u, 2u, &at));
    return 0;
}
