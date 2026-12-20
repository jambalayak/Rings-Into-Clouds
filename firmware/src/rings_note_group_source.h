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


/* Build a chord-to-chord transition without losing the old pitch set.
 * For a slide, common pitches are rearticulated under the existing owner;
 * added pitches start and removed pitches end. For a non-slide, all old
 * pitches end before the new chord starts. Empty groups are omitted.
 * The output array and count are committed only after every group validates.
 */
static inline int ric_rings_note_group_build_transition(
    ric_rings_note_group_t out[3], uint8_t *out_count,
    uint32_t block_samples, uint32_t sample_offset, uint8_t source,
    uint16_t owner_id, uint8_t velocity,
    const uint8_t *old_notes, uint32_t old_count,
    const uint8_t *new_notes, uint32_t new_count, uint8_t slide)
{
    ric_rings_note_group_t candidate[3];
    uint8_t off_notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
    uint8_t retrigger_notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
    uint8_t on_notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
    uint32_t off_count = 0u, retrigger_count = 0u, on_count = 0u;
    uint32_t i, j;
    uint8_t count = 0u;

    if (!out || !out_count || !owner_id || !velocity || velocity > 127u ||
        (source != RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
         source != RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR) ||
        old_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        new_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        (old_count && !old_notes) || (new_count && !new_notes) ||
        !new_count || slide > 1u)
        return 0;

    for (i = 0u; i < old_count; ++i) {
        if (old_notes[i] > 127u) return 0;
        for (j = 0u; j < i; ++j)
            if (old_notes[j] == old_notes[i]) return 0;
    }
    for (i = 0u; i < new_count; ++i) {
        if (new_notes[i] > 127u) return 0;
        for (j = 0u; j < i; ++j)
            if (new_notes[j] == new_notes[i]) return 0;
    }

    if (!slide) {
        /* A normal step boundary rearticulates the complete new chord. */
        for (i = 0u; i < old_count; ++i)
            off_notes[off_count++] = old_notes[i];
        for (i = 0u; i < new_count; ++i)
            on_notes[on_count++] = new_notes[i];
    } else {
        for (i = 0u; i < old_count; ++i) {
            for (j = 0u; j < new_count && new_notes[j] != old_notes[i]; ++j)
                ;
            if (j < new_count)
                retrigger_notes[retrigger_count++] = old_notes[i];
            else
                off_notes[off_count++] = old_notes[i];
        }
        for (i = 0u; i < new_count; ++i) {
            for (j = 0u; j < old_count && old_notes[j] != new_notes[i]; ++j)
                ;
            if (j == old_count)
                on_notes[on_count++] = new_notes[i];
        }
    }

    if (off_count && !ric_rings_note_group_build(&candidate[count],
            block_samples, sample_offset, RIC_RINGS_NOTE_OFF, source,
            owner_id, 0u, off_notes, off_count))
        return 0;
    if (off_count) ++count;
    if (retrigger_count && !ric_rings_note_group_build(&candidate[count],
            block_samples, sample_offset, RIC_RINGS_NOTE_RETRIGGER, source,
            owner_id, velocity, retrigger_notes, retrigger_count))
        return 0;
    if (retrigger_count) ++count;
    if (on_count && !ric_rings_note_group_build(&candidate[count],
            block_samples, sample_offset, RIC_RINGS_NOTE_ON, source,
            owner_id, velocity, on_notes, on_count))
        return 0;
    if (on_count) ++count;

    if (!count) return 0;
    for (i = 0u; i < count; ++i) out[i] = candidate[i];
    *out_count = count;
    return 1;
}


/* Adapt the sequencer's mixed step-note array without ever forwarding drum
 * lane hits. The first pitched_count entries are the pitched chord; skip_mask
 * uses the original array bit positions, matching seq_step's skip semantics.
 * The caller supplies the previously saved Rings chord, not the mixed
 * seq_notes[] list (which may contain drum lane notes). */
static inline int ric_rings_seq_build_step_transition(
    ric_rings_note_group_t out[3], uint8_t *out_count,
    uint32_t block_samples, uint32_t sample_offset,
    uint16_t owner_id, uint8_t velocity,
    const uint8_t *old_rings_notes, uint32_t old_rings_count,
    const uint8_t *mixed_step_notes, uint32_t pitched_count,
    uint32_t skip_mask, uint8_t slide)
{
    uint8_t pitched[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
    uint32_t i, count = 0u;
    if (!mixed_step_notes || !pitched_count ||
        pitched_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES)
        return 0;
    for (i = 0u; i < pitched_count; ++i) {
        if (!(skip_mask & (1u << i)))
            pitched[count++] = mixed_step_notes[i];
    }
    if (!count) return 0;
    return ric_rings_note_group_build_transition(out, out_count,
        block_samples, sample_offset, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
        owner_id, velocity, old_rings_notes, old_rings_count,
        pitched, count, slide);
}


#ifdef __cplusplus
}
#endif
#endif
