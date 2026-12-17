/* SPDX-License-Identifier: GPL-3.0-only
 * Tail-aware logical voice-slot lifetime policy for the Rings renderer.
 *
 * A released note does not imply a silent resonator. Keep the DSP voice slot
 * occupied until its measured per-voice peak has stayed at/below a caller-
 * selected threshold for a caller-selected number of complete blocks.
 * This helper is deliberately independent of DSP and is not wired to audio.
 */
#ifndef RIC_RINGS_TAIL_TRACKER_H
#define RIC_RINGS_TAIL_TRACKER_H

#include <stdint.h>

typedef struct {
    uint8_t occupied;
    uint8_t held;
    uint16_t quiet_blocks;
} ric_rings_tail_voice_t;

static inline void ric_rings_tail_voice_init(ric_rings_tail_voice_t *voice)
{
    if (!voice) return;
    voice->occupied = 0u;
    voice->held = 0u;
    voice->quiet_blocks = 0u;
}

/* Claim only a genuinely free slot. A ringing/releasing voice cannot be
 * stolen merely because its note owner has released it. */
static inline int ric_rings_tail_voice_claim(ric_rings_tail_voice_t *voice)
{
    if (!voice || voice->occupied) return 0;
    voice->occupied = 1u;
    voice->held = 1u;
    voice->quiet_blocks = 0u;
    return 1;
}

/* Logical note release: the voice remains occupied while its resonator tail
 * is audible. Audio processing must continue for this slot after this call. */
static inline int ric_rings_tail_voice_release(ric_rings_tail_voice_t *voice)
{
    if (!voice || !voice->occupied || !voice->held) return 0;
    voice->held = 0u;
    voice->quiet_blocks = 0u;
    return 1;
}

/* Observe one complete block's per-voice peak. A quiet block is peak <=
 * threshold. The slot becomes reusable only after quiet_blocks_required
 * consecutive quiet blocks. A held note can never be freed by this meter.
 * Returns 1 when the slot is free after observation, otherwise 0.
 */
static inline int ric_rings_tail_voice_observe(
    ric_rings_tail_voice_t *voice, uint32_t peak, uint32_t threshold,
    uint16_t quiet_blocks_required)
{
    if (!voice || !quiet_blocks_required) return 0;
    if (!voice->occupied) return 1;
    if (voice->held) {
        voice->quiet_blocks = 0u;
        return 0;
    }
    if (peak > threshold) {
        voice->quiet_blocks = 0u;
        return 0;
    }
    if (voice->quiet_blocks < quiet_blocks_required)
        ++voice->quiet_blocks;
    if (voice->quiet_blocks >= quiet_blocks_required) {
        voice->occupied = 0u;
        voice->held = 0u;
        voice->quiet_blocks = 0u;
        return 1;
    }
    return 0;
}

static inline void ric_rings_tail_voice_release_all(
    ric_rings_tail_voice_t *voices, uint32_t count)
{
    uint32_t i;
    if (!voices) return;
    for (i = 0u; i < count; ++i) {
        if (voices[i].occupied) {
            voices[i].held = 0u;
            voices[i].quiet_blocks = 0u;
        }
    }
}

#endif
