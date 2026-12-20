#include <assert.h>
#include <stdint.h>
#include "firmware/src/rings_external_seq_offset.h"

int main(void)
{
    uint32_t at = 99u;

    /* Segment origin and overdue threshold are both due immediately. */
    assert(ric_external_seq_threshold_offset(100u, 100u, 100u,
        12u, 20u, 64u, &at));
    assert(at == 12u);
    assert(ric_external_seq_threshold_offset(100u, 100u, 99u,
        12u, 20u, 64u, &at));
    assert(at == 12u);

    /* Interior crossings use the first sample at/after the phase crossing. */
    assert(ric_external_seq_threshold_offset(100u, 100u, 125u,
        12u, 20u, 64u, &at));
    assert(at == 17u); /* ceil(25 * 20 / 100) */
    assert(ric_external_seq_threshold_offset(100u, 100u, 126u,
        12u, 20u, 64u, &at));
    assert(at == 18u); /* ceil(26 * 20 / 100) */

    /* The phase end is exclusive; the next segment owns that threshold. */
    at = 77u;
    assert(!ric_external_seq_threshold_offset(100u, 100u, 200u,
        12u, 20u, 64u, &at));
    assert(at == 77u);

    /* Zero phase advance cannot reach a future threshold. */
    assert(!ric_external_seq_threshold_offset(100u, 0u, 101u,
        12u, 20u, 64u, &at));
    assert(at == 77u);

    /* Zero-sample segments can only dispatch already-due work at origin. */
    assert(ric_external_seq_threshold_offset(100u, 100u, 100u,
        12u, 0u, 64u, &at));
    assert(at == 12u);
    assert(!ric_external_seq_threshold_offset(100u, 100u, 101u,
        12u, 0u, 64u, &at));

    /* Invalid origins, spans, block sizes and phase overflow fail closed. */
    assert(!ric_external_seq_threshold_offset(0u, 1u, 0u,
        64u, 0u, 64u, &at));
    assert(!ric_external_seq_threshold_offset(0u, 1u, 0u,
        12u, 53u, 64u, &at));
    assert(!ric_external_seq_threshold_offset(0u, 1u, 0u,
        0u, 0u, 0u, &at));
    assert(!ric_external_seq_threshold_offset(UINT32_MAX - 2u, 8u, UINT32_MAX,
        0u, 8u, 64u, &at));
    assert(!ric_external_seq_threshold_offset(100u, 100u, 201u,
        12u, 20u, 64u, &at));
    return 0;
}
