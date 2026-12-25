/* SPDX-License-Identifier: GPL-3.0-only
 * Small fixed-point stereo four-line feedback-delay-network reverb.
 *
 * The opt-in RIC runtime calls this on the master output overlay after
 * mix_block() and before the USB tap. Caller owns static storage and lifecycle.
 */
#ifndef RIC_STEREO_REVERB_H
#define RIC_STEREO_REVERB_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RIC_REVERB_LINE_COUNT 4u
#define RIC_REVERB_MEMORY_BYTES 6828u
#define RIC_REVERB_MAX_FEEDBACK_Q15 32112u

typedef struct {
    int16_t delay_0[701];
    int16_t delay_1[809];
    int16_t delay_2[907];
    int16_t delay_3[997];
    uint32_t write_0, write_1, write_2, write_3;
    int32_t damp_0, damp_1, damp_2, damp_3;
    uint16_t feedback_q15;
    uint16_t damping_q15;
    uint16_t mix_q15;
    uint16_t loud_count_0, loud_count_1, loud_count_2, loud_count_3;
    volatile uint32_t param_seq;
    volatile uint32_t pending_feedback_q15;
    volatile uint32_t pending_damping_q15;
    volatile uint32_t pending_mix_q15;
    volatile uint32_t pending_bypass;
    volatile uint32_t clear_request;
    volatile uint32_t tail_active;
    uint8_t bypass;
    uint8_t initialised;
    uint8_t sleeping;
} ric_stereo_reverb_t;

void ric_stereo_reverb_init(ric_stereo_reverb_t *state);
int32_t ric_stereo_reverb_set_params(ric_stereo_reverb_t *state,
                                    uint16_t feedback_q15,
                                    uint16_t damping_q15,
                                    uint16_t mix_q15,
                                    uint32_t bypass);
/* Interleaved signed Q15 stereo. Processes tails while bypassed; bypass only
 * selects dry output. Returns -1 without touching output for invalid input. */
int32_t ric_stereo_reverb_process(ric_stereo_reverb_t *state,
                                  const int16_t *input,
                                  int16_t *output,
                                  uint32_t frames);
/* Wet-only return for a shared send bus. Bypass returns silence while
 * preserving the existing network's tail processing. */
int32_t ric_stereo_reverb_process_wet(ric_stereo_reverb_t *state,
                                     const int16_t *input,
                                     int16_t *output,
                                     uint32_t frames);
/* Queues a tail clear for the next process block; safe from the UI/main loop. */
void ric_stereo_reverb_clear(ric_stereo_reverb_t *state);
/* Intended for main-loop/status use, not the audio interrupt. */
uint32_t ric_stereo_reverb_tail_active(const ric_stereo_reverb_t *state);

#ifdef __cplusplus
}
#endif
#endif
