/* SPDX-License-Identifier: GPL-3.0-only
 * Stable, source-local identities for Rings note-group events.
 */
#ifndef RIC_RINGS_NOTE_OWNER_IDS_H
#define RIC_RINGS_NOTE_OWNER_IDS_H

#include <stdint.h>

/* MIDI ownership follows the physical input identity, not the routed track
 * or expanded chord pitch. All tones from one channel/source-note press use
 * the same ID. The 1-based range is 1..2048. */
static inline uint16_t ric_rings_midi_owner_id(uint32_t channel, uint32_t note)
{
    if (channel >= 16u || note >= 128u) return 0u;
    return (uint16_t)(channel * 128u + note + 1u);
}

/* Keyboard ownership follows the physical key, so two keys mapped to the
 * same pitch remain independent. The FM-1 keyboard has 27 physical keys. */
static inline uint16_t ric_rings_keyboard_owner_id(uint32_t key)
{
    if (key >= 27u) return 0u;
    return (uint16_t)(key + 1u);
}

/* Sequencer and ARP each keep one allocator per source lane. Allocate only
 * when a new owner begins; retain the returned ID through ties/slides or an
 * ARP chord's full gate, and reuse it for ratchet/retrigger events. */
typedef struct {
    uint16_t last;
} ric_rings_owner_allocator_t;

static inline void ric_rings_owner_allocator_init(
    ric_rings_owner_allocator_t *allocator)
{
    if (allocator) allocator->last = 0u;
}

static inline uint16_t ric_rings_owner_allocator_next(
    ric_rings_owner_allocator_t *allocator)
{
    if (!allocator) return 0u;
    allocator->last = (uint16_t)(allocator->last + 1u);
    if (!allocator->last) allocator->last = 1u;
    return allocator->last;
}

#endif
