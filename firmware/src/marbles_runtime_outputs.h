/* SPDX-License-Identifier: GPL-3.0-only
 * Producer-to-audio Marbles control snapshot.
 *
 * The latest-value snapshot is diagnostic only. The bounded SPSC event queue
 * is the loss-detecting handoff for every scheduled event. sample_offset is
 * relative to the producer block.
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
#define MARBLES_RUNTIME_EVENT_CAPACITY 64u
#define MARBLES_RUNTIME_EVENT_MASK (MARBLES_RUNTIME_EVENT_CAPACITY - 1u)

typedef struct {
    uint32_t sample_offset;
    uint32_t sample_ticks;
    uint8_t note;
    int16_t x1, x2, x3, y;
    uint8_t t1, t2, t3;
} marbles_runtime_event_t;

typedef struct {
    volatile uint32_t write_index;
    volatile uint32_t read_index;
    volatile uint32_t discard_until;
    volatile uint8_t overflow;
    marbles_runtime_event_t entries[MARBLES_RUNTIME_EVENT_CAPACITY];
} marbles_runtime_event_queue_t;

extern volatile marbles_runtime_event_queue_t marbles_runtime_event_queue;

static inline void marbles_runtime_event_queue_init(
        volatile marbles_runtime_event_queue_t *queue)
{
    if (!queue) return;
    __atomic_store_n(&queue->read_index, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&queue->write_index, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&queue->discard_until, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&queue->overflow, 0u, __ATOMIC_RELAXED);
}

/* Invalidate the current stream at a transport/clock epoch boundary. The
 * consumer observes pop result 2 and discards the queued prefix before using
 * records from the new epoch. */
static inline void marbles_runtime_event_queue_invalidate(
        volatile marbles_runtime_event_queue_t *queue)
{
    if (queue) {
        uint32_t boundary = __atomic_load_n(&queue->write_index, __ATOMIC_ACQUIRE);
        __atomic_store_n(&queue->discard_until, boundary, __ATOMIC_RELAXED);
        __atomic_store_n(&queue->overflow, 1u, __ATOMIC_RELEASE);
    }
}

/* Single producer / single consumer. The producer never overwrites unread
 * records: a full queue raises overflow and rejects the new record. */
static inline uint8_t marbles_runtime_event_queue_push(
        volatile marbles_runtime_event_queue_t *queue,
        const marbles_runtime_event_t *event)
{
    uint32_t write_index, read_index;
    volatile marbles_runtime_event_t *slot;
    if (!queue || !event) return 0u;
    write_index = __atomic_load_n(&queue->write_index, __ATOMIC_RELAXED);
    read_index = __atomic_load_n(&queue->read_index, __ATOMIC_ACQUIRE);
    if ((uint32_t)(write_index - read_index) >= MARBLES_RUNTIME_EVENT_CAPACITY) {
        __atomic_store_n(&queue->discard_until, write_index, __ATOMIC_RELAXED);
        __atomic_store_n(&queue->overflow, 1u, __ATOMIC_RELEASE);
        return 0u;
    }
    slot = &queue->entries[write_index & MARBLES_RUNTIME_EVENT_MASK];
    __atomic_store_n(&slot->sample_offset, event->sample_offset, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->sample_ticks, event->sample_ticks, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->note, event->note, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->x1, event->x1, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->x2, event->x2, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->x3, event->x3, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->y, event->y, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->t1, event->t1, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->t2, event->t2, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->t3, event->t3, __ATOMIC_RELAXED);
    __atomic_store_n(&queue->write_index, write_index + 1u, __ATOMIC_RELEASE);
    return 1u;
}

/* Read the next event without consuming it. This lets the audio consumer
 * preserve block-relative timing while dispatching controls at bounded DSP
 * chunk boundaries. Returns 1 for a record, 0 when empty, 2 on overflow. */
static inline uint8_t marbles_runtime_event_queue_peek(
        volatile marbles_runtime_event_queue_t *queue,
        marbles_runtime_event_t *event)
{
    uint32_t read_index, write_index;
    const volatile marbles_runtime_event_t *slot;
    if (!queue || !event) return 0u;
    if (__atomic_load_n(&queue->overflow, __ATOMIC_ACQUIRE)) return 2u;
    read_index = __atomic_load_n(&queue->read_index, __ATOMIC_RELAXED);
    write_index = __atomic_load_n(&queue->write_index, __ATOMIC_ACQUIRE);
    if (read_index == write_index) return 0u;
    slot = &queue->entries[read_index & MARBLES_RUNTIME_EVENT_MASK];
    event->sample_offset = __atomic_load_n(&slot->sample_offset, __ATOMIC_RELAXED);
    event->sample_ticks = __atomic_load_n(&slot->sample_ticks, __ATOMIC_RELAXED);
    event->note = __atomic_load_n(&slot->note, __ATOMIC_RELAXED);
    event->x1 = __atomic_load_n(&slot->x1, __ATOMIC_RELAXED);
    event->x2 = __atomic_load_n(&slot->x2, __ATOMIC_RELAXED);
    event->x3 = __atomic_load_n(&slot->x3, __ATOMIC_RELAXED);
    event->y = __atomic_load_n(&slot->y, __ATOMIC_RELAXED);
    event->t1 = __atomic_load_n(&slot->t1, __ATOMIC_RELAXED);
    event->t2 = __atomic_load_n(&slot->t2, __ATOMIC_RELAXED);
    event->t3 = __atomic_load_n(&slot->t3, __ATOMIC_RELAXED);
    return 1u;
}

/* Returns 1 for a record, 0 when empty, and 2 on overflow. Overflow is
 * fail-closed: the consumer discards the unread prefix and acknowledges it. */
static inline uint8_t marbles_runtime_event_queue_pop(
        volatile marbles_runtime_event_queue_t *queue,
        marbles_runtime_event_t *event)
{
    uint32_t read_index, write_index;
    const volatile marbles_runtime_event_t *slot;
    if (!queue || !event) return 0u;
    if (__atomic_exchange_n(&queue->overflow, 0u, __ATOMIC_ACQ_REL)) {
        write_index = __atomic_load_n(&queue->discard_until, __ATOMIC_ACQUIRE);
        __atomic_store_n(&queue->read_index, write_index, __ATOMIC_RELEASE);
        return 2u;
    }
    read_index = __atomic_load_n(&queue->read_index, __ATOMIC_RELAXED);
    write_index = __atomic_load_n(&queue->write_index, __ATOMIC_ACQUIRE);
    if (read_index == write_index) return 0u;
    slot = &queue->entries[read_index & MARBLES_RUNTIME_EVENT_MASK];
    event->sample_offset = __atomic_load_n(&slot->sample_offset, __ATOMIC_RELAXED);
    event->sample_ticks = __atomic_load_n(&slot->sample_ticks, __ATOMIC_RELAXED);
    event->note = __atomic_load_n(&slot->note, __ATOMIC_RELAXED);
    event->x1 = __atomic_load_n(&slot->x1, __ATOMIC_RELAXED);
    event->x2 = __atomic_load_n(&slot->x2, __ATOMIC_RELAXED);
    event->x3 = __atomic_load_n(&slot->x3, __ATOMIC_RELAXED);
    event->y = __atomic_load_n(&slot->y, __ATOMIC_RELAXED);
    event->t1 = __atomic_load_n(&slot->t1, __ATOMIC_RELAXED);
    event->t2 = __atomic_load_n(&slot->t2, __ATOMIC_RELAXED);
    event->t3 = __atomic_load_n(&slot->t3, __ATOMIC_RELAXED);
    __atomic_store_n(&queue->read_index, read_index + 1u, __ATOMIC_RELEASE);
    return 1u;
}

#endif
