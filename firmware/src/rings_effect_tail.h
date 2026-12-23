/* SPDX-License-Identifier: GPL-3.0-only
 * Shared Rings mixer effect-tail continuation policy.
 */
#ifndef RIC_RINGS_EFFECT_TAIL_H
#define RIC_RINGS_EFFECT_TAIL_H

#include <stdint.h>

/* Mirrors mix_part's established tail rule. rings_active means the Rings
 * owner renderer reports active resonator output/tail for this block.
 * Once it goes inactive, preserve mono DIST/INSERT state for the same bounded
 * number of silent blocks as the legacy part mixer. */
static inline int ric_rings_effect_tail_continue(
    uint8_t *tail, int rings_active, int effects_enabled, int insert_enabled)
{
    if (!tail)
        return 0;
    if (rings_active) {
        *tail = insert_enabled ? 64u : 16u;
        return 1;
    }
    if (!*tail || !effects_enabled || !--(*tail))
        return 0;
    return 1;
}

#endif
