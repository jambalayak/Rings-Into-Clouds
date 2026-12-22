/* SPDX-License-Identifier: GPL-3.0-only
 * Producer-to-audio Marbles control snapshot.
 *
 * A single producer publishes each scheduled event with a bounded seqlock.
 * Readers must use marbles_runtime_output_read(); direct field reads are not
 * a coherent snapshot. sample_offset is relative to the producer block.
 */
#ifndef RIC_MARBLES_RUNTIME_OUTPUTS_H
#define RIC_MARBLES_RUNTIME_OUTPUTS_H
#include <stdint.h>

typedef struct {
    volatile uint32_t sequence;
    volatile uint32_t sample_offset;
    volatile int16_t x1, x2, x3, y;
    volatile uint8_t t1, t2, t3;
} marbles_runtime_output_snapshot_t;

typedef struct {
    uint32_t sample_offset;
    int16_t x1, x2, x3, y;
    uint8_t t1, t2, t3;
} marbles_runtime_output_t;

extern volatile marbles_runtime_output_snapshot_t marbles_runtime_output_snapshot;

/* Single-writer API. Keep the odd/even sequence protocol around every field
 * update. GNU atomic builtins provide compiler and target memory barriers. */
static inline uint32_t marbles_runtime_output_write_begin(
        volatile marbles_runtime_output_snapshot_t *snapshot)
{
    uint32_t sequence = __atomic_load_n(&snapshot->sequence, __ATOMIC_RELAXED);
    uint32_t odd = (sequence + 1u) | 1u;
    __atomic_store_n(&snapshot->sequence, odd, __ATOMIC_SEQ_CST);
    return odd;
}

static inline void marbles_runtime_output_write_end(
        volatile marbles_runtime_output_snapshot_t *snapshot, uint32_t odd)
{
    __atomic_store_n(&snapshot->sequence, odd + 1u, __ATOMIC_RELEASE);
}

/* Bounded reader: false means the producer was writing or changed the data
 * during all attempts. Never spin in the audio consumer. */
static inline uint8_t marbles_runtime_output_read(
        const volatile marbles_runtime_output_snapshot_t *snapshot,
        marbles_runtime_output_t *output)
{
    uint32_t attempt;
    if (!snapshot || !output) return 0u;
    for (attempt = 0u; attempt < 3u; ++attempt) {
        uint32_t before = __atomic_load_n(&snapshot->sequence, __ATOMIC_ACQUIRE);
        uint32_t after;
        if (before & 1u) continue;
        output->sample_offset = __atomic_load_n(&snapshot->sample_offset, __ATOMIC_RELAXED);
        output->x1 = __atomic_load_n(&snapshot->x1, __ATOMIC_RELAXED);
        output->x2 = __atomic_load_n(&snapshot->x2, __ATOMIC_RELAXED);
        output->x3 = __atomic_load_n(&snapshot->x3, __ATOMIC_RELAXED);
        output->y = __atomic_load_n(&snapshot->y, __ATOMIC_RELAXED);
        output->t1 = __atomic_load_n(&snapshot->t1, __ATOMIC_RELAXED);
        output->t2 = __atomic_load_n(&snapshot->t2, __ATOMIC_RELAXED);
        output->t3 = __atomic_load_n(&snapshot->t3, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        after = __atomic_load_n(&snapshot->sequence, __ATOMIC_ACQUIRE);
        if (before == after && !(after & 1u)) return 1u;
    }
    return 0u;
}
#endif
