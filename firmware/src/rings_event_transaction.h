#ifndef RIC_RINGS_EVENT_TRANSACTION_H
#define RIC_RINGS_EVENT_TRANSACTION_H

#include <stdint.h>
#include "rings_note_group_batch.h"
#include "rings_midi_bulk_release.h"

#define RIC_RINGS_SEQ_GROUP_CAPACITY 45u
#define RIC_RINGS_KEYBOARD_GROUP_CAPACITY 27u
#define RIC_RINGS_ARP_GROUP_CAPACITY 14u
#define RIC_RINGS_STRUM_CAPACITY 2u
#define RIC_RINGS_MIDI_BULK_RELEASE_CAPACITY 64u
#define RIC_RINGS_MIDI_EVENT_CAPACITY 144u
#define RIC_RINGS_RELEASE_ALL_CAPACITY 16u

typedef struct {
    uint16_t block_samples;
    uint8_t count, overflow;
    ric_rings_note_group_t groups[RIC_RINGS_SEQ_GROUP_CAPACITY];
} ric_rings_seq_group_lane_t;

typedef struct {
    uint16_t block_samples;
    uint8_t count, overflow;
    ric_rings_note_group_t groups[RIC_RINGS_KEYBOARD_GROUP_CAPACITY];
} ric_rings_keyboard_group_lane_t;

typedef struct {
    uint16_t block_samples;
    uint8_t count, overflow;
    ric_rings_note_group_t groups[RIC_RINGS_ARP_GROUP_CAPACITY];
} ric_rings_arp_group_lane_t;

/* T1/T3 are Rings strums; Marbles T2 is master clock and is reserved. */
enum { RIC_RINGS_STRUM_T1 = 1u, RIC_RINGS_STRUM_T3 = 2u };
typedef struct {
    uint16_t sample_offset;
    uint8_t trigger_mask, reserved;
} ric_rings_trigger_event_t;

typedef struct {
    uint16_t sample_offset, order;
} ric_rings_release_all_event_t;

typedef struct {
    uint16_t block_samples;
    uint8_t count, overflow;
    ric_rings_trigger_event_t events[RIC_RINGS_STRUM_CAPACITY];
} ric_rings_strum_lane_t;

typedef struct {
    ric_rings_note_group_batch_t midi;
    uint8_t midi_bulk_count, midi_bulk_overflow;
    uint16_t midi_event_count, midi_order_next;
    uint16_t midi_group_order[RIC_RINGS_NOTE_GROUP_CAPACITY];
    uint16_t midi_bulk_order[RIC_RINGS_MIDI_BULK_RELEASE_CAPACITY];
    ric_rings_midi_bulk_release_t midi_bulk[RIC_RINGS_MIDI_BULK_RELEASE_CAPACITY];
    ric_rings_keyboard_group_lane_t keyboard;
    ric_rings_seq_group_lane_t sequencer;
    ric_rings_arp_group_lane_t arp;
    ric_rings_strum_lane_t strum;
    uint8_t release_all, release_all_count, release_all_overflow;
    ric_rings_release_all_event_t release_all_events[RIC_RINGS_RELEASE_ALL_CAPACITY];
    uint8_t validated, failed_closed;
} ric_rings_event_transaction_t;

enum {
    RIC_RINGS_ACTION_RELEASE_ALL = 1u,
    RIC_RINGS_ACTION_NOTE_GROUP = 2u,
    RIC_RINGS_ACTION_STRUM = 3u,
    RIC_RINGS_ACTION_MIDI_RELEASE_MASK = 4u
};
enum {
    RIC_RINGS_LANE_KEYBOARD = 0u,
    RIC_RINGS_LANE_MIDI = 1u,
    RIC_RINGS_LANE_SEQUENCER = 2u,
    RIC_RINGS_LANE_ARP = 3u,
    RIC_RINGS_LANE_STRUM = 4u
};

typedef struct {
    uint16_t sample_offset;
    uint8_t kind, lane;
    ric_rings_note_group_t group;
    ric_rings_trigger_event_t strum;
    ric_rings_midi_bulk_release_t midi_bulk;
} ric_rings_event_action_t;

typedef struct {
    uint8_t keyboard, midi, midi_bulk, sequencer, arp, strum;
    uint8_t release_pending, release_all_event;
} ric_rings_event_cursor_t;

static inline void ric_rings_event_transaction_init(
    ric_rings_event_transaction_t *tx, uint32_t block_samples)
{
    if (!tx) return;
    ric_rings_note_group_batch_init(&tx->midi, block_samples);
    tx->keyboard.block_samples = tx->sequencer.block_samples =
        tx->arp.block_samples = tx->strum.block_samples =
        block_samples <= 65535u ? (uint16_t)block_samples : 0u;
    tx->keyboard.count = tx->keyboard.overflow = 0u;
    tx->sequencer.count = tx->sequencer.overflow = 0u;
    tx->arp.count = tx->arp.overflow = 0u;
    tx->strum.count = tx->strum.overflow = 0u;
    tx->midi_bulk_count = tx->midi_bulk_overflow = 0u;
    tx->midi_event_count = tx->midi_order_next = 0u;
    tx->release_all = tx->release_all_count = tx->release_all_overflow = 0u;
    tx->validated = 0u;
    tx->failed_closed = 0u;
}

static inline int ric_rings_event_lane_push(
    ric_rings_note_group_t *groups, uint8_t *count, uint8_t *overflow,
    uint16_t block_samples, uint32_t capacity,
    const ric_rings_note_group_t *group, uint8_t expected_source)
{
    uint32_t at;
    if (!groups || !count || !overflow || *overflow) return 0;
    if (!ric_rings_note_group_valid(group, block_samples) ||
        group->source != expected_source) {
        *count = 0u;
        *overflow = 1u;
        return 0;
    }
    if (*count >= capacity) {
        *count = 0u;
        *overflow = 1u;
        return 0;
    }
    at = *count;
    while (at && groups[at - 1u].sample_offset > group->sample_offset) {
        groups[at] = groups[at - 1u];
        --at;
    }
    groups[at] = *group;
    ++*count;
    return 1;
}

static inline int ric_rings_event_push_keyboard(
    ric_rings_event_transaction_t *tx, const ric_rings_note_group_t *group)
{
    if (!tx || tx->failed_closed) return 0;
    tx->validated = 0u;
    return ric_rings_event_lane_push(tx->keyboard.groups, &tx->keyboard.count,
        &tx->keyboard.overflow, tx->keyboard.block_samples,
        RIC_RINGS_KEYBOARD_GROUP_CAPACITY, group,
        RIC_RINGS_NOTE_SOURCE_KEYBOARD);
}
static inline int ric_rings_event_push_sequencer(
    ric_rings_event_transaction_t *tx, const ric_rings_note_group_t *group)
{
    if (!tx || tx->failed_closed) return 0;
    tx->validated = 0u;
    return ric_rings_event_lane_push(tx->sequencer.groups, &tx->sequencer.count,
        &tx->sequencer.overflow, tx->sequencer.block_samples,
        RIC_RINGS_SEQ_GROUP_CAPACITY, group,
        RIC_RINGS_NOTE_SOURCE_SEQUENCER);
}
static inline int ric_rings_event_push_arp(
    ric_rings_event_transaction_t *tx, const ric_rings_note_group_t *group)
{
    if (!tx || tx->failed_closed) return 0;
    tx->validated = 0u;
    return ric_rings_event_lane_push(tx->arp.groups, &tx->arp.count,
        &tx->arp.overflow, tx->arp.block_samples,
        RIC_RINGS_ARP_GROUP_CAPACITY, group,
        RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR);
}
static inline void ric_rings_event_midi_poison(ric_rings_event_transaction_t *tx)
{
    tx->midi.count = 0u;
    tx->midi.overflow = 1u;
    tx->midi_bulk_count = 0u;
    tx->midi_bulk_overflow = 1u;
    tx->midi_event_count = 0u;
}

static inline int ric_rings_event_push_midi(
    ric_rings_event_transaction_t *tx, const ric_rings_note_group_t *group)
{
    uint32_t at;
    if (!tx || tx->failed_closed) return 0;
    tx->validated = 0u;
    if (!group || group->source != RIC_RINGS_NOTE_SOURCE_MIDI ||
        !ric_rings_note_group_valid(group, tx->midi.block_samples) ||
        tx->midi.overflow || tx->midi_bulk_overflow ||
        tx->midi_order_next >= RIC_RINGS_MIDI_EVENT_CAPACITY ||
        tx->midi.count >= RIC_RINGS_NOTE_GROUP_CAPACITY) {
        ric_rings_event_midi_poison(tx);
        return 0;
    }
    at = tx->midi.count;
    while (at && tx->midi.groups[at - 1u].sample_offset > group->sample_offset) {
        tx->midi.groups[at] = tx->midi.groups[at - 1u];
        tx->midi_group_order[at] = tx->midi_group_order[at - 1u];
        --at;
    }
    tx->midi.groups[at] = *group;
    tx->midi_group_order[at] = tx->midi_order_next++;
    ++tx->midi.count;
    ++tx->midi_event_count;
    return 1;
}

static inline int ric_rings_event_push_midi_bulk_release(
    ric_rings_event_transaction_t *tx,
    const ric_rings_midi_bulk_release_t *event)
{
    uint32_t at;
    if (!tx || tx->failed_closed) return 0;
    tx->validated = 0u;
    if (!event || !ric_rings_midi_bulk_release_valid(event, tx->midi.block_samples) ||
        tx->midi.overflow || tx->midi_bulk_overflow ||
        tx->midi_bulk_count >= RIC_RINGS_MIDI_BULK_RELEASE_CAPACITY ||
        tx->midi_order_next >= RIC_RINGS_MIDI_EVENT_CAPACITY) {
        ric_rings_event_midi_poison(tx);
        return 0;
    }
    at = tx->midi_bulk_count;
    while (at && tx->midi_bulk[at - 1u].sample_offset > event->sample_offset) {
        tx->midi_bulk[at] = tx->midi_bulk[at - 1u];
        tx->midi_bulk_order[at] = tx->midi_bulk_order[at - 1u];
        --at;
    }
    tx->midi_bulk[at] = *event;
    tx->midi_bulk_order[at] = tx->midi_order_next++;
    ++tx->midi_bulk_count;
    ++tx->midi_event_count;
    return 1;
}

/* Convert any malformed/overflowed producer block into a valid release-only
 * transaction. A consumer must never apply a partial set of note transitions. */
static inline void ric_rings_event_transaction_fail_closed(
    ric_rings_event_transaction_t *tx)
{
    if (!tx) return;
    if (!tx->midi.block_samples) tx->midi.block_samples = 1u;
    tx->keyboard.block_samples = tx->sequencer.block_samples =
        tx->arp.block_samples = tx->strum.block_samples = tx->midi.block_samples;
    tx->midi.count = tx->midi.overflow = 0u;
    tx->midi_bulk_count = tx->midi_bulk_overflow = 0u;
    tx->midi_event_count = tx->midi_order_next = 0u;
    tx->keyboard.count = tx->keyboard.overflow = 0u;
    tx->sequencer.count = tx->sequencer.overflow = 0u;
    tx->arp.count = tx->arp.overflow = 0u;
    tx->strum.count = tx->strum.overflow = 0u;
    tx->release_all = 1u;
    tx->release_all_count = tx->release_all_overflow = 0u;
    tx->validated = 0u;
    tx->failed_closed = 1u;
}

static inline void ric_rings_event_request_release_all_at(
    ric_rings_event_transaction_t *tx, uint32_t sample_offset)
{
    if (!tx || tx->failed_closed) return;
    tx->validated = 0u;
    if (!tx->midi.block_samples || sample_offset >= tx->midi.block_samples ||
        tx->midi.overflow || tx->midi_bulk_overflow ||
        tx->release_all_overflow || tx->failed_closed > 1u ||
        tx->release_all_count >= RIC_RINGS_RELEASE_ALL_CAPACITY ||
        tx->midi_order_next >= RIC_RINGS_MIDI_EVENT_CAPACITY) {
        ric_rings_event_transaction_fail_closed(tx);
        return;
    }
    {
        uint32_t at = tx->release_all_count;
        ric_rings_release_all_event_t event;
        event.sample_offset = (uint16_t)sample_offset;
        event.order = tx->midi_order_next++;
        while (at && tx->release_all_events[at - 1u].sample_offset > event.sample_offset) {
            tx->release_all_events[at] = tx->release_all_events[at - 1u];
            --at;
        }
        tx->release_all_events[at] = event;
        ++tx->release_all_count;
        ++tx->midi_event_count;
    }
}

static inline void ric_rings_event_request_release_all(
    ric_rings_event_transaction_t *tx)
{
    if (!tx || tx->failed_closed) return;
    tx->release_all = 1u;
    tx->validated = 0u;
}

static inline int ric_rings_event_push_strum(
    ric_rings_event_transaction_t *tx, uint32_t sample_offset,
    uint8_t trigger)
{
    uint32_t at;
    ric_rings_trigger_event_t event;
    if (!tx || tx->failed_closed) return 0;
    tx->validated = 0u;
    if (tx->strum.overflow || !tx->strum.block_samples ||
        sample_offset >= tx->strum.block_samples ||
        (!trigger || (trigger & (uint8_t)~(RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3)))) {
        tx->strum.count = 0u;
        tx->strum.overflow = 1u;
        return 0;
    }
    if (tx->strum.count >= RIC_RINGS_STRUM_CAPACITY) {
        tx->strum.count = 0u;
        tx->strum.overflow = 1u;
        return 0;
    }
    event.sample_offset = (uint16_t)sample_offset;
    event.trigger_mask = trigger;
    event.reserved = 0u;
    at = tx->strum.count;
    while (at && tx->strum.events[at - 1u].sample_offset > event.sample_offset) {
        tx->strum.events[at] = tx->strum.events[at - 1u];
        --at;
    }
    tx->strum.events[at] = event;
    ++tx->strum.count;
    return 1;
}

static inline int ric_rings_event_transaction_validate(
    ric_rings_event_transaction_t *tx)
{
    uint32_t i;
    uint16_t previous_offset;
    if (!tx || !tx->midi.block_samples ||
        tx->midi.overflow || tx->midi_bulk_overflow || tx->keyboard.overflow ||
        tx->sequencer.overflow || tx->arp.overflow || tx->strum.overflow ||
        tx->keyboard.block_samples != tx->midi.block_samples ||
        tx->sequencer.block_samples != tx->midi.block_samples ||
        tx->arp.block_samples != tx->midi.block_samples ||
        tx->strum.block_samples != tx->midi.block_samples ||
        tx->midi.count > RIC_RINGS_NOTE_GROUP_CAPACITY ||
        tx->midi_bulk_count > RIC_RINGS_MIDI_BULK_RELEASE_CAPACITY ||
        tx->midi_event_count != (uint16_t)tx->midi.count + tx->midi_bulk_count +
            tx->release_all_count ||
        tx->midi_event_count > RIC_RINGS_MIDI_EVENT_CAPACITY ||
        tx->midi_order_next != tx->midi_event_count ||
        tx->midi_order_next > RIC_RINGS_MIDI_EVENT_CAPACITY ||
        tx->release_all_overflow ||
        tx->release_all_count > RIC_RINGS_RELEASE_ALL_CAPACITY ||
        tx->keyboard.count > RIC_RINGS_KEYBOARD_GROUP_CAPACITY ||
        tx->sequencer.count > RIC_RINGS_SEQ_GROUP_CAPACITY ||
        tx->arp.count > RIC_RINGS_ARP_GROUP_CAPACITY ||
        tx->strum.count > RIC_RINGS_STRUM_CAPACITY ||
        tx->release_all > 1u ||
        (tx->failed_closed && (!tx->release_all || tx->midi.count ||
         tx->midi_bulk_count || tx->midi_event_count || tx->keyboard.count ||
         tx->sequencer.count || tx->arp.count || tx->strum.count ||
         tx->release_all_count))) {
        if (tx) tx->validated = 0u;
        return 0;
    }
#define RIC_CHECK_LANE(lane_name, expected_source_value) \
    previous_offset = 0u; \
    for (i = 0u; i < tx->lane_name.count; ++i) { \
        const ric_rings_note_group_t *g = &tx->lane_name.groups[i]; \
        if (!ric_rings_note_group_valid(g, tx->midi.block_samples) || \
            g->source != (expected_source_value) || \
            (i && g->sample_offset < previous_offset)) { tx->validated = 0u; return 0; } \
        previous_offset = g->sample_offset; \
    }
    RIC_CHECK_LANE(keyboard, RIC_RINGS_NOTE_SOURCE_KEYBOARD)
    RIC_CHECK_LANE(sequencer, RIC_RINGS_NOTE_SOURCE_SEQUENCER)
    RIC_CHECK_LANE(arp, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR)
#undef RIC_CHECK_LANE
    previous_offset = 0u;
    for (i = 0u; i < tx->midi.count; ++i) {
        const ric_rings_note_group_t *g = &tx->midi.groups[i];
        if (!ric_rings_note_group_valid(g, tx->midi.block_samples) ||
            g->source != RIC_RINGS_NOTE_SOURCE_MIDI ||
            (i && g->sample_offset < previous_offset)) {
            tx->validated = 0u;
            return 0;
        }
        previous_offset = g->sample_offset;
    }
    previous_offset = 0u;
    for (i = 0u; i < tx->midi_bulk_count; ++i) {
        if (!ric_rings_midi_bulk_release_valid(&tx->midi_bulk[i], tx->midi.block_samples) ||
            (i && tx->midi_bulk[i].sample_offset < previous_offset) ||
            tx->midi_bulk_order[i] >= tx->midi_order_next) {
            tx->validated = 0u;
            return 0;
        }
        previous_offset = tx->midi_bulk[i].sample_offset;
    }
    {
        uint8_t seen[RIC_RINGS_MIDI_EVENT_CAPACITY / 8u] = {0};
        for (i = 0u; i < tx->midi.count; ++i) {
            uint16_t order = tx->midi_group_order[i];
            uint8_t bit;
            if (order >= tx->midi_order_next) { tx->validated = 0u; return 0; }
            bit = (uint8_t)(1u << (order & 7u));
            if (seen[order >> 3] & bit) { tx->validated = 0u; return 0; }
            seen[order >> 3] |= bit;
        }
        for (i = 0u; i < tx->midi_bulk_count; ++i) {
            uint16_t order = tx->midi_bulk_order[i];
            uint8_t bit;
            if (order >= tx->midi_order_next) { tx->validated = 0u; return 0; }
            bit = (uint8_t)(1u << (order & 7u));
            if (seen[order >> 3] & bit) { tx->validated = 0u; return 0; }
            seen[order >> 3] |= bit;
        }
        previous_offset = 0u;
        for (i = 0u; i < tx->release_all_count; ++i) {
            uint16_t order = tx->release_all_events[i].order;
            uint8_t bit;
            if (tx->release_all_events[i].sample_offset >= tx->midi.block_samples ||
                (i && tx->release_all_events[i].sample_offset < previous_offset) ||
                order >= tx->midi_order_next) { tx->validated = 0u; return 0; }
            previous_offset = tx->release_all_events[i].sample_offset;
            bit = (uint8_t)(1u << (order & 7u));
            if (seen[order >> 3] & bit) { tx->validated = 0u; return 0; }
            seen[order >> 3] |= bit;
        }
    }
    previous_offset = 0u;
    for (i = 0u; i < tx->strum.count; ++i) {
        const ric_rings_trigger_event_t *e = &tx->strum.events[i];
        if (e->sample_offset >= tx->midi.block_samples ||
            (i && e->sample_offset < previous_offset) || e->reserved != 0u ||
            (!e->trigger_mask ||
             (e->trigger_mask & (uint8_t)~(RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3)))) {
            tx->validated = 0u;
            return 0;
        }
        previous_offset = e->sample_offset;
    }
    tx->validated = 1u;
    return 1;
}

static inline void ric_rings_event_cursor_init(
    const ric_rings_event_transaction_t *tx, ric_rings_event_cursor_t *cursor)
{
    if (!cursor) return;
    cursor->keyboard = cursor->midi = cursor->midi_bulk = cursor->sequencer =
        cursor->arp = cursor->strum = 0u;
    cursor->release_pending = (uint8_t)(tx && tx->release_all);
    cursor->release_all_event = 0u;
}

/* Merge order at equal offsets follows events_block: keyboard, MIDI FIFO,
 * sequencer, ARP; strums follow note updates. Block-start RELEASE_ALL is first;
 * a MIDI-ordered RELEASE_ALL is merged at its exact MIDI FIFO position. */
static inline int ric_rings_event_transaction_next(
    const ric_rings_event_transaction_t *tx, ric_rings_event_cursor_t *cursor,
    ric_rings_event_action_t *action)
{
    uint32_t best_offset = UINT32_MAX, best_order = UINT32_MAX, lane = UINT32_MAX;
    uint8_t midi_bulk_best = 0u;
    if (!tx || !cursor || !action || !tx->validated) return 0;
    if (cursor->release_pending) {
        cursor->release_pending = 0u;
        action->sample_offset = 0u;
        action->kind = RIC_RINGS_ACTION_RELEASE_ALL;
        action->lane = 0u;
        return 1;
    }
#define RIC_CANDIDATE(lane_id, cursor_field, lane_field) \
    if (cursor->cursor_field < tx->lane_field.count && \
        (tx->lane_field.groups[cursor->cursor_field].sample_offset < best_offset || \
         (tx->lane_field.groups[cursor->cursor_field].sample_offset == best_offset && \
          (lane_id) < lane))) { \
        best_offset = tx->lane_field.groups[cursor->cursor_field].sample_offset; \
        lane = (lane_id); \
    }
    RIC_CANDIDATE(RIC_RINGS_LANE_KEYBOARD, keyboard, keyboard)
    if (cursor->midi < tx->midi.count &&
        (tx->midi.groups[cursor->midi].sample_offset < best_offset ||
         (tx->midi.groups[cursor->midi].sample_offset == best_offset &&
          (RIC_RINGS_LANE_MIDI < lane ||
           (lane == RIC_RINGS_LANE_MIDI &&
            tx->midi_group_order[cursor->midi] < best_order))))) {
        best_offset = tx->midi.groups[cursor->midi].sample_offset;
        best_order = tx->midi_group_order[cursor->midi];
        lane = RIC_RINGS_LANE_MIDI;
        midi_bulk_best = 0u;
    }
    if (cursor->midi_bulk < tx->midi_bulk_count &&
        (tx->midi_bulk[cursor->midi_bulk].sample_offset < best_offset ||
         (tx->midi_bulk[cursor->midi_bulk].sample_offset == best_offset &&
          (RIC_RINGS_LANE_MIDI < lane ||
           (lane == RIC_RINGS_LANE_MIDI &&
            tx->midi_bulk_order[cursor->midi_bulk] < best_order))))) {
        best_offset = tx->midi_bulk[cursor->midi_bulk].sample_offset;
        best_order = tx->midi_bulk_order[cursor->midi_bulk];
        lane = RIC_RINGS_LANE_MIDI;
        midi_bulk_best = 1u;
    }
    if (cursor->release_all_event < tx->release_all_count &&
        (tx->release_all_events[cursor->release_all_event].sample_offset < best_offset ||
         (tx->release_all_events[cursor->release_all_event].sample_offset == best_offset &&
          (RIC_RINGS_LANE_MIDI < lane ||
           (lane == RIC_RINGS_LANE_MIDI &&
            tx->release_all_events[cursor->release_all_event].order < best_order))))) {
        best_offset = tx->release_all_events[cursor->release_all_event].sample_offset;
        best_order = tx->release_all_events[cursor->release_all_event].order;
        lane = RIC_RINGS_LANE_MIDI;
        midi_bulk_best = 2u;
    }
    RIC_CANDIDATE(RIC_RINGS_LANE_SEQUENCER, sequencer, sequencer)
    RIC_CANDIDATE(RIC_RINGS_LANE_ARP, arp, arp)
#undef RIC_CANDIDATE
    if (cursor->strum < tx->strum.count &&
        (tx->strum.events[cursor->strum].sample_offset < best_offset ||
         (tx->strum.events[cursor->strum].sample_offset == best_offset &&
          RIC_RINGS_LANE_STRUM < lane))) {
        best_offset = tx->strum.events[cursor->strum].sample_offset;
        lane = RIC_RINGS_LANE_STRUM;
    }
    if (lane == UINT32_MAX) return 0;
    action->sample_offset = (uint16_t)best_offset;
    action->lane = (uint8_t)lane;
    if (lane == RIC_RINGS_LANE_STRUM) {
        action->kind = RIC_RINGS_ACTION_STRUM;
        action->strum = tx->strum.events[cursor->strum++];
    } else {
        if (lane != RIC_RINGS_LANE_MIDI || !midi_bulk_best)
            action->kind = RIC_RINGS_ACTION_NOTE_GROUP;
        switch (lane) {
        case RIC_RINGS_LANE_KEYBOARD:
            action->group = tx->keyboard.groups[cursor->keyboard++];
            break;
        case RIC_RINGS_LANE_MIDI:
            if (midi_bulk_best == 2u) {
                action->kind = RIC_RINGS_ACTION_RELEASE_ALL;
                cursor->release_all_event++;
            } else if (midi_bulk_best == 1u) {
                action->kind = RIC_RINGS_ACTION_MIDI_RELEASE_MASK;
                action->midi_bulk = tx->midi_bulk[cursor->midi_bulk++];
            } else {
                action->group = tx->midi.groups[cursor->midi++];
            }
            break;
        case RIC_RINGS_LANE_SEQUENCER:
            action->group = tx->sequencer.groups[cursor->sequencer++];
            break;
        default:
            action->group = tx->arp.groups[cursor->arp++];
            break;
        }
    }
    return 1;
}

#endif
