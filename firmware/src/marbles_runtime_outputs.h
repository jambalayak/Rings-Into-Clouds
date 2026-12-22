/* SPDX-License-Identifier: GPL-3.0-only
 * Producer-to-audio Marbles control snapshot.
 *
 * Updated once for each scheduled Marbles step by seq.c. sample_offset is
 * relative to the current producer block. Readers should copy the complete
 * snapshot only after the producer block is published; this is not a DSP ABI.
 */
#ifndef RIC_MARBLES_RUNTIME_OUTPUTS_H
#define RIC_MARBLES_RUNTIME_OUTPUTS_H
#include <stdint.h>
typedef struct {
    uint32_t sample_offset;
    int16_t x1, x2, x3, y;
    uint8_t t1, t2, t3;
} marbles_runtime_output_snapshot_t;
extern volatile marbles_runtime_output_snapshot_t marbles_runtime_output_snapshot;
#endif
