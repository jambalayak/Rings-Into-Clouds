/* SPDX-License-Identifier: GPL-3.0-only
 * Runtime configuration for Marbles X1/X2 -> Rings pitch modulation.
 */
#ifndef RIC_MARBLES_RINGS_PITCH_CONFIG_H
#define RIC_MARBLES_RINGS_PITCH_CONFIG_H

#include <stdint.h>

#define MARBLES_RINGS_PITCH_SPAN_DEFAULT 12u
#define MARBLES_RINGS_PITCH_SPAN_MAX 48u

typedef struct {
    /* Byte-sized volatile setting: safe to publish from the UI/control side
     * while the audio ISR reads it once for each generated Marbles event. */
    volatile uint8_t span_semitones;
} marbles_rings_pitch_config_t;

/* The firmware owns one live configuration. Its default is the user-approved
 * +/-12-semitone span; the setting remains runtime-configurable up to +/-48. */
extern volatile marbles_rings_pitch_config_t marbles_rings_pitch_config;

static inline uint8_t marbles_rings_pitch_span_get(void)
{
    uint8_t span = marbles_rings_pitch_config.span_semitones;
    return span > MARBLES_RINGS_PITCH_SPAN_MAX
        ? MARBLES_RINGS_PITCH_SPAN_MAX : span;
}

static inline void marbles_rings_pitch_span_set(uint8_t span_semitones)
{
    marbles_rings_pitch_config.span_semitones =
        span_semitones > MARBLES_RINGS_PITCH_SPAN_MAX
            ? MARBLES_RINGS_PITCH_SPAN_MAX : span_semitones;
}

#endif
