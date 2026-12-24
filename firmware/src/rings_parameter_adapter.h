/* SPDX-License-Identifier: GPL-3.0-only
 * Pure, no-storage conversion from the Rings UI slots to the CPU1 audio snapshot.
 */
#ifndef RIC_RINGS_PARAMETER_ADAPTER_H
#define RIC_RINGS_PARAMETER_ADAPTER_H

#include <stdint.h>
#include "rings_clouds_abi.h"

#define RIC_RINGS_PARAMETER_SLOT_MAX 127u
#define RIC_RINGS_PARAMETER_DEFAULT_SLOT 64u
#define RIC_RINGS_PARAMETER_MODEL_COUNT 5u
#define RIC_RINGS_PARAMETER_PITCH_MIN (-24)
#define RIC_RINGS_PARAMETER_PITCH_MAX 24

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

/* E0 selects one of the five retained Rings models. */
static inline int ric_rings_parameter_model_from_slot(uint32_t slot, uint32_t *model)
{
    if (!model || slot >= RIC_RINGS_PARAMETER_MODEL_COUNT)
        return 0;
    *model = slot;
    return 1;
}

/* E1/E6/E7: pitch is a semitone transpose, STRUM enables T1/T3 strumming,
 * and FM is a normalised model performance control. */
static inline int ric_rings_parameter_performance_from_slots(
    ric_rings_performance_t *performance,
    int32_t pitch_semitones, uint32_t strum_enabled, uint32_t fm)
{
    if (!performance ||
        pitch_semitones < RIC_RINGS_PARAMETER_PITCH_MIN ||
        pitch_semitones > RIC_RINGS_PARAMETER_PITCH_MAX ||
        strum_enabled > 1u || fm > RIC_RINGS_PARAMETER_SLOT_MAX)
        return 0;
    performance->tonic = (float)pitch_semitones;
    performance->internal_strum = (uint8_t)strum_enabled;
    performance->fm = (float)fm / 127.0f;
    return 1;
}

#endif
