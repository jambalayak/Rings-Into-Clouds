/* SPDX-License-Identifier: GPL-3.0-only
 * Atomic, sample-ordered reduction of a validated Rings event transaction.
 */
#ifndef RIC_RINGS_PITCH_TIMELINE_H
#define RIC_RINGS_PITCH_TIMELINE_H

#include <stdint.h>
#include "rings_event_transaction.h"
#include "rings_pitch_reducer.h"

#define RIC_RINGS_PITCH_TIMELINE_CAPACITY \
    (RIC_RINGS_MIDI_EVENT_CAPACITY + RIC_RINGS_KEYBOARD_GROUP_CAPACITY + \
     RIC_RINGS_SEQ_GROUP_CAPACITY + RIC_RINGS_ARP_GROUP_CAPACITY + \
     RIC_RINGS_STRUM_CAPACITY + 1u)

typedef struct {
    uint16_t sample_offset;
    uint8_t action_kind, trigger_mask;
    ric_rings_pitch_result_t pitch;
} ric_rings_pitch_timeline_event_t;

typedef struct {
    uint16_t block_samples, count;
    ric_rings_pitch_timeline_event_t events[RIC_RINGS_PITCH_TIMELINE_CAPACITY];
} ric_rings_pitch_timeline_t;

static inline int ric_rings_pitch_timeline_append(
    ric_rings_pitch_timeline_t *timeline, uint16_t offset, uint8_t kind,
    uint8_t trigger, const ric_rings_pitch_result_t *pitch)
{
    ric_rings_pitch_timeline_event_t *event;
    if (!timeline || !pitch ||
        timeline->count >= RIC_RINGS_PITCH_TIMELINE_CAPACITY) return 0;
    event = &timeline->events[timeline->count++];
    event->sample_offset = offset;
    event->action_kind = kind;
    event->trigger_mask = trigger;
    event->pitch = *pitch;
    return 1;
}

/* The transaction must already have passed ric_rings_event_transaction_validate.
 * Both the ownership state and output timeline are committed only if every
 * action can be reduced. No DSP call is made here. */
static inline int ric_rings_pitch_timeline_build(
    const ric_rings_event_transaction_t *tx,
    ric_rings_pitch_reducer_t *state,
    ric_rings_pitch_timeline_t *timeline)
{
    ric_rings_pitch_reducer_t next_state;
    ric_rings_pitch_timeline_t next_timeline = {0};
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action;
    ric_rings_pitch_result_t result;
    if (!tx || !state || !timeline || !tx->validated || state->overflow ||
        !tx->midi.block_samples) return 0;
    next_state = *state;
    next_timeline.block_samples = tx->midi.block_samples;
    ric_rings_event_cursor_init(tx, &cursor);
    while (ric_rings_event_transaction_next(tx, &cursor, &action)) {
        uint8_t trigger = 0u;
        switch (action.kind) {
        case RIC_RINGS_ACTION_RELEASE_ALL:
            ric_rings_pitch_reducer_release_all(&next_state, &result);
            break;
        case RIC_RINGS_ACTION_NOTE_GROUP:
            if (!ric_rings_pitch_reducer_apply_group(&next_state,
                    &action.group, tx->midi.block_samples, &result)) return 0;
            break;
        case RIC_RINGS_ACTION_MIDI_RELEASE_MASK:
            if (!ric_rings_pitch_reducer_midi_release(&next_state,
                    &action.midi_bulk, tx->midi.block_samples, &result)) return 0;
            break;
        case RIC_RINGS_ACTION_STRUM:
            trigger = action.strum.trigger_mask;
            result.valid = next_state.selected.valid;
            result.note = next_state.selected.note;
            result.velocity = next_state.selected.velocity;
            result.source = next_state.selected.source;
            result.owner_id = next_state.selected.owner_id;
            result.selection_changed = 0u;
            result.pitch_changed = 0u;
            result.articulate = 0u;
            break;
        default:
            return 0;
        }
        if (!ric_rings_pitch_timeline_append(&next_timeline,
                action.sample_offset, action.kind, trigger, &result)) return 0;
    }
    *state = next_state;
    *timeline = next_timeline;
    return 1;
}

#endif
