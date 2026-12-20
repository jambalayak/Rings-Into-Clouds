/* SPDX-License-Identifier: GPL-3.0-only
 * Source-aware chord group construction for Rings producer adapters.
 */
#ifndef RIC_RINGS_NOTE_GROUP_SOURCE_H
#define RIC_RINGS_NOTE_GROUP_SOURCE_H

#include <stdint.h>
#include "rings_note_group_batch.h"
#include "rings_note_owner_ids.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Build one complete source-owner chord transition. The caller supplies the
 * saved chord pitch set for both ON and OFF; do not rebuild an OFF chord from
 * current controls. Output is unchanged when validation fails. */
static inline int ric_rings_note_group_build(
    ric_rings_note_group_t *out, uint32_t block_samples,
    uint32_t sample_offset, uint8_t kind, uint8_t source,
    uint16_t owner_id, uint8_t velocity,
    const uint8_t *notes, uint32_t note_count)
{
    ric_rings_note_group_t candidate;
    uint32_t i;
    if (!out || !notes || note_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        !note_count || sample_offset > 65535u)
        return 0;

    candidate.sample_offset = (uint16_t)sample_offset;
    candidate.owner_id = owner_id;
    candidate.kind = kind;
    candidate.source = source;
    candidate.note_count = (uint8_t)note_count;
    candidate.velocity = velocity;
    for (i = 0u; i < note_count; ++i)
        candidate.notes[i] = notes[i];

    if (!ric_rings_note_group_valid(&candidate, block_samples))
        return 0;
    *out = candidate;
    return 1;
}

/* MIDI identity is the incoming channel/source-note pair, never the routed
 * track or a chord-expanded pitch. All tones from one press share its ID. */
static inline int ric_rings_note_group_build_midi(
    ric_rings_note_group_t *out, uint32_t block_samples,
    uint32_t sample_offset, uint8_t kind, uint8_t channel,
    uint8_t source_note, uint8_t velocity,
    const uint8_t *notes, uint32_t note_count)
{
    uint16_t owner_id = ric_rings_midi_owner_id(channel, source_note);
    return owner_id && ric_rings_note_group_build(out, block_samples,
        sample_offset, kind, RIC_RINGS_NOTE_SOURCE_MIDI, owner_id,
        velocity, notes, note_count);
}

/* Sequencer and ARP use caller-owned IDs retained across the complete
 * gate/tie lifetime. Do not derive IDs from pitch: pitches can change while
 * an owner is held, and one owner can represent a chord. */
static inline int ric_rings_note_group_build_sequencer(
    ric_rings_note_group_t *out, uint32_t block_samples,
    uint32_t sample_offset, uint8_t kind, uint16_t owner_id,
    uint8_t velocity, const uint8_t *notes, uint32_t note_count)
{
    return ric_rings_note_group_build(out, block_samples, sample_offset,
        kind, RIC_RINGS_NOTE_SOURCE_SEQUENCER, owner_id, velocity,
        notes, note_count);
}

static inline int ric_rings_note_group_build_arp(
    ric_rings_note_group_t *out, uint32_t block_samples,
    uint32_t sample_offset, uint8_t kind, uint16_t owner_id,
    uint8_t velocity, const uint8_t *notes, uint32_t note_count)
{
    return ric_rings_note_group_build(out, block_samples, sample_offset,
        kind, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, owner_id, velocity,
        notes, note_count);
}

/* Keyboard identity is the physical key index, not the resulting pitch.
 * Chord tones from one physical key share its ID. */
static inline int ric_rings_note_group_build_keyboard(
    ric_rings_note_group_t *out, uint32_t block_samples,
    uint32_t sample_offset, uint8_t kind, uint8_t physical_key,
    uint8_t velocity, const uint8_t *notes, uint32_t note_count)
{
    uint16_t owner_id = ric_rings_keyboard_owner_id(physical_key);
    return owner_id && ric_rings_note_group_build(out, block_samples,
        sample_offset, kind, RIC_RINGS_NOTE_SOURCE_KEYBOARD, owner_id,
        velocity, notes, note_count);
}

#ifdef __cplusplus
}
#endif
#endif
