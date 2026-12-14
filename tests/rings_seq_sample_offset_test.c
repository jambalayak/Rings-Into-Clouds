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

    /* Unsigned wrap is not silently interpreted as a valid interval. */
    assert(!ric_seq_internal_threshold_offset(UINT32_MAX - 2u, 8u, 2u, &at));
    return 0;
}
