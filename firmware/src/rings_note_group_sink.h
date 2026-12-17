/* SPDX-License-Identifier: GPL-3.0-only
 * Single-pass note-group observation seam for Rings source adapters.
 */
#ifndef RIC_RINGS_NOTE_GROUP_SINK_H
#define RIC_RINGS_NOTE_GROUP_SINK_H

#include "rings_event_transaction.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The callback performs the existing audible note dispatch for one already
 * decided group. The sink is diagnostic/staging only: a full, invalid or
 * absent transaction must never suppress the legacy callback. */
typedef void (*ric_rings_note_group_legacy_fn)(
    void *context, const ric_rings_note_group_t *group);

static inline int ric_rings_note_group_sink_stage(
    ric_rings_event_transaction_t *tx,
    const ric_rings_note_group_t *group)
{
    if (!tx || !group) return 0;
    switch (group->source) {
    case RIC_RINGS_NOTE_SOURCE_KEYBOARD:
        return ric_rings_event_push_keyboard(tx, group);
    case RIC_RINGS_NOTE_SOURCE_MIDI:
        return ric_rings_event_push_midi(tx, group);
    case RIC_RINGS_NOTE_SOURCE_SEQUENCER:
        return ric_rings_event_push_sequencer(tx, group);
    case RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR:
        return ric_rings_event_push_arp(tx, group);
    default:
        return 0;
    }
}

/* Invoke exactly once after the caller has completed its source-specific
 * recording/ownership decisions. The legacy callback is unconditional with
 * respect to transaction staging, preserving audible behaviour during
 * migration. A false return means only that the diagnostic transaction did
 * not accept the group; it does not mean the legacy dispatch was skipped. */
static inline int ric_rings_note_group_sink_emit(
    ric_rings_event_transaction_t *tx,
    const ric_rings_note_group_t *group,
    ric_rings_note_group_legacy_fn legacy_dispatch,
    void *legacy_context)
{
    int staged;
    if (!group || !legacy_dispatch) return 0;
    staged = ric_rings_note_group_sink_stage(tx, group);
    legacy_dispatch(legacy_context, group);
    return staged;
}

#ifdef __cplusplus
}
#endif
#endif
