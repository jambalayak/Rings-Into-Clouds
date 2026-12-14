#include <assert.h>
#include <stdint.h>
#include "firmware/src/rings_seq_sample_offset.h"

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
