/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include "marbles_runtime_outputs.h"

int main(void)
{
    volatile marbles_runtime_output_snapshot_t snapshot = {0};
    marbles_runtime_output_t output = {0};
    uint32_t odd = marbles_runtime_output_write_begin(&snapshot);
    assert(odd & 1u);
    snapshot.sample_offset = 37u;
    snapshot.x1 = -123;
    snapshot.x2 = 456;
    snapshot.x3 = -789;
    snapshot.y = 321;
    snapshot.t1 = 1u;
    snapshot.t2 = 1u;
    snapshot.t3 = 0u;

    /* An in-progress write is never exposed as a valid snapshot. */
    assert(!marbles_runtime_output_read(&snapshot, &output));
    marbles_runtime_output_write_end(&snapshot, odd);
    assert(marbles_runtime_output_read(&snapshot, &output));
    assert(output.sample_offset == 37u);
    assert(output.x1 == -123 && output.x2 == 456 && output.x3 == -789);
    assert(output.y == 321);
    assert(output.t1 == 1u && output.t2 == 1u && output.t3 == 0u);
    assert(!marbles_runtime_output_read(&snapshot, 0));
    assert(!marbles_runtime_output_read(0, &output));
    return 0;
}
