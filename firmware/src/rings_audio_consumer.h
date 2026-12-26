/* SPDX-License-Identifier: GPL-3.0-only
 * CPU1 Rings audio-consumer C boundary.
 */
#ifndef RIC_RINGS_AUDIO_CONSUMER_H
#define RIC_RINGS_AUDIO_CONSUMER_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Main-context startup, after CPU2 startup and before audio_init(). */
int32_t ric_audio_consumer_init(void);
/* Audio-ISR call after events_block() has completed the producer transaction.
 * On success, returned stereo OUT/AUX remain valid until the next transaction. */
int32_t ric_audio_consumer_process(const float *input, uint32_t input_frames,
                                   const float **rings_out,
                                   const float **rings_aux,
                                   uint32_t *output_frames,
                                   uint32_t *rings_active);
uint32_t ric_audio_consumer_faulted(void);
/* CPU1 context: 0 healthy; 1 merge, 2 input rate, 3 strummer,
 * 4 dispatch, 5 renderer, 6 drain, 7 output rate. */
/* Low byte: owned lanes; next byte: released undrained lanes. */
uint32_t ric_audio_consumer_lane_counts(void);
uint32_t ric_audio_consumer_fault_stage(void);
#ifdef __cplusplus
}
#endif
#endif
