/* SPDX-License-Identifier: GPL-3.0-only
 * Compact channel-scoped MIDI owner release masks.
 */
#ifndef RIC_RINGS_MIDI_BULK_RELEASE_H
#define RIC_RINGS_MIDI_BULK_RELEASE_H
#include <stdint.h>
#define RIC_RINGS_MIDI_OWNER_MASK_BYTES 16u

typedef struct {
    uint16_t sample_offset;
    uint8_t channel, reserved;
    uint8_t owners[RIC_RINGS_MIDI_OWNER_MASK_BYTES];
} ric_rings_midi_bulk_release_t;

static inline void ric_rings_midi_owner_mask_clear(uint8_t owners[16])
{
    uint32_t i;
    if (!owners) return;
    for (i = 0u; i < RIC_RINGS_MIDI_OWNER_MASK_BYTES; ++i) owners[i] = 0u;
}
static inline int ric_rings_midi_owner_mask_set(uint8_t owners[16], uint32_t note)
{
    if (!owners || note >= 128u) return 0;
    owners[note >> 3] |= (uint8_t)(1u << (note & 7u));
    return 1;
}
static inline int ric_rings_midi_owner_mask_has(const uint8_t owners[16], uint32_t note)
{
    return owners && note < 128u &&
        (owners[note >> 3] & (uint8_t)(1u << (note & 7u))) != 0u;
}
static inline int ric_rings_midi_owner_mask_empty(const uint8_t owners[16])
{
    uint32_t i;
    if (!owners) return 1;
    for (i = 0u; i < RIC_RINGS_MIDI_OWNER_MASK_BYTES; ++i)
        if (owners[i]) return 0;
    return 1;
}
static inline int ric_rings_midi_bulk_release_valid(
    const ric_rings_midi_bulk_release_t *event, uint32_t block_samples)
{
    return event && block_samples > 0u && block_samples <= 65535u &&
        event->sample_offset < block_samples && event->channel < 16u &&
        event->reserved == 0u && !ric_rings_midi_owner_mask_empty(event->owners);
}
static inline int ric_rings_midi_bulk_release_build(
    ric_rings_midi_bulk_release_t *out, uint32_t block_samples,
    uint32_t sample_offset, uint32_t channel, const uint8_t owners[16])
{
    ric_rings_midi_bulk_release_t candidate;
    uint32_t i;
    if (!out || !owners || block_samples > 65535u ||
        sample_offset > 65535u || channel >= 16u) return 0;
    candidate.sample_offset = (uint16_t)sample_offset;
    candidate.channel = (uint8_t)channel;
    candidate.reserved = 0u;
    for (i = 0u; i < RIC_RINGS_MIDI_OWNER_MASK_BYTES; ++i)
        candidate.owners[i] = owners[i];
    if (!ric_rings_midi_bulk_release_valid(&candidate, block_samples)) return 0;
    *out = candidate;
    return 1;
}
#endif
