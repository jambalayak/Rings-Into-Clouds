/* SPDX-License-Identifier: GPL-3.0-only
 * Pure, no-storage conversion for the approved provisional Rings base state.
 * Engine descriptors, migration, MODEL/POLY modulation and E6/E7 ranges remain
 * deliberately outside this adapter.
 */
#ifndef RIC_RINGS_PARAMETER_ADAPTER_H
#define RIC_RINGS_PARAMETER_ADAPTER_H

#include <stdint.h>
#include "rings_clouds_abi.h"

#define RIC_RINGS_PARAMETER_SLOT_MAX 127u
#define RIC_RINGS_PARAMETER_DEFAULT_SLOT 64u
#define RIC_RINGS_PITCH_SPAN_DEFAULT_SEMITONES 12u

/* Initialise exact neutral performance defaults and the approved 0.5 patch
 * defaults. Callers may then apply stored E2..E5 values using the converter
 * below. X1/X2 pitch span is producer-owned and is not part of this snapshot.
 */
static inline void ric_rings_parameter_defaults(
    ric_rings_performance_t *performance,
    ric_rings_patch_t *patch)
{
    if (performance) {
        performance->strum = 0u;
        performance->internal_exciter = 1u;
        performance->internal_strum = 0u;
        performance->internal_note = 0u;
        performance->tonic = 0.0f;
        performance->note = 0.0f;
        performance->fm = 0.0f;
        performance->chord = 0;
    }
    if (patch) {
        patch->structure = 0.5f;
        patch->brightness = 0.5f;
        patch->damping = 0.5f;
        patch->position = 0.5f;
    }
}

/* E2..E5: stored 0..127 maps linearly to [0,1]. Reject before changing the
 * destination if any pointer/value is invalid. The nearest integer stored
 * midpoint is 64 (64/127), while the fresh default above is exactly 0.5.
 */
static inline int ric_rings_parameter_patch_from_slots(
    ric_rings_patch_t *patch,
    uint32_t structure, uint32_t brightness,
    uint32_t damping, uint32_t position)
{
    if (!patch ||
        structure > RIC_RINGS_PARAMETER_SLOT_MAX ||
        brightness > RIC_RINGS_PARAMETER_SLOT_MAX ||
        damping > RIC_RINGS_PARAMETER_SLOT_MAX ||
        position > RIC_RINGS_PARAMETER_SLOT_MAX)
        return 0;

    patch->structure = (float)structure / 127.0f;
    patch->brightness = (float)brightness / 127.0f;
    patch->damping = (float)damping / 127.0f;
    patch->position = (float)position / 127.0f;
    return 1;
}

#endif
