/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: stable C boundary for the pinned Mutable Instruments DSP.
 * DSP types remain private to the C++ implementation. No audio route is attached here. */
#ifndef RIC_RINGS_CLOUDS_ABI_H
#define RIC_RINGS_CLOUDS_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Raw upstream Clouds granular parameters. Values use the pinned Clouds DSP's
 * native float units; UI conversion/ranges are defined by the page layer. */
/* Stable C representation of Rings part-level performance and patch state.
 * Flags are uint32_t (0 or 1); chord is 0..10. Float fields use Rings native units. */
typedef struct {
    uint32_t strum;
    uint32_t internal_exciter;
    uint32_t internal_strum;
    uint32_t internal_note;
    float tonic;
    float note;
    float fm;
    int32_t chord;
} ric_rings_performance_t;

typedef struct {
    float structure;
    float brightness;
    float damping;
    float position;
} ric_rings_patch_t;

/* Pure preflight used before advancing converter/DSP state. */
int32_t ric_rings_validate_stream_inputs(const ric_rings_performance_t *performance_state,
                                         const ric_rings_patch_t *patch);

typedef struct {
    float position, size, pitch, density, texture, dry_wet;
    float stereo_spread, feedback, reverb;
    uint32_t freeze;
} ric_clouds_params_t;

typedef struct {
    uint32_t rings_part_bytes;
    uint32_t rings_strummer_bytes;
    uint32_t clouds_processor_bytes;
    uint32_t clouds_large_buffer_bytes;
    uint32_t clouds_small_buffer_bytes;
} ric_dsp_sizes_t;

/* Called by the firmware boot path only to root the linked DSP code and storage.
 * It does not construct, initialise, prepare or process either processor. */
uint32_t ric_dsp_link_anchor(void);
uint32_t ric_dsp_abi_version(void);
void ric_dsp_get_sizes(ric_dsp_sizes_t *sizes);

/* Explicit lifecycle and processing entry points for the later audio-integration gate.
 * These are deliberately not called by the current firmware audio path. */
int32_t ric_dsp_construct(void);
/* sample_rate_hz must be exactly 48000: the pinned Rings DSP is fixed at
 * 48 kHz. FM-1's ~44.1176 kHz stream must be resampled before this boundary. */
int32_t ric_dsp_init(uint32_t sample_rate_hz, uint32_t inter_onset_us);
/* Product selectors: five Rings models (0..4) and polyphony 1, 2 or 4 only.
 * Return 0 on acceptance, -1 before changing DSP state on invalid input. */
int32_t ric_rings_set_model(uint32_t model);
int32_t ric_rings_set_polyphony(uint32_t polyphony);
/* Strummer updates caller-owned performance state and accepts up to 141 converted
 * Rings-rate frames per call. Rings Part consumes that state in chunks of at most
 * 24 frames. Both reject invalid pointers/state/ranges/block sizes with -1. */
int32_t ric_rings_strummer_process(const float *exciter, uint32_t frames,
                                    ric_rings_performance_t *performance_state);
typedef struct {
    uint16_t sample_offset;
    uint8_t source_mask; /* bit 0 = T1, bit 1 = T2 */
    uint8_t reserved;
} ric_rings_strum_event_t;
/* Event-aware form of the Part renderer. Accepts at most two ordered events
 * within one Rings chunk (maximum 24 frames). Invalid requests are rejected
 * before DSP state or output buffers are changed. */
int32_t ric_rings_process_events(const ric_rings_performance_t *performance_state,
                                 const ric_rings_patch_t *patch,
                                 const float *input, float *out, float *aux,
                                 uint32_t frames,
                                 const ric_rings_strum_event_t *events,
                                 uint32_t event_count);
typedef struct {
    uint16_t sample_offset;
    uint16_t reserved;
    float note;
} ric_rings_pitch_event_t;
/* Single-voice String-model pitch timeline. Strum must be false for this
 * prototype API; combined pitch+strum timelines are a separate integration step. */
int32_t ric_rings_process_pitch_events(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_pitch_event_t *events, uint32_t event_count);
int32_t ric_rings_process_timeline(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_pitch_event_t *pitch_events, uint32_t pitch_event_count,
    const ric_rings_strum_event_t *strum_events, uint32_t strum_event_count);
int32_t ric_rings_process(const ric_rings_performance_t *performance_state,
                          const ric_rings_patch_t *patch,
                          const float *input, float *out, float *aux, uint32_t frames);
/* Select a pinned Clouds mode (0..3); returns -1 if current workspace cannot
 * safely prepare that mode. Prepare must run outside the audio interrupt. */
int32_t ric_clouds_set_mode(uint32_t mode);
int32_t ric_clouds_prepare(void);
/* No-op until DSP init and a successful Prepare; maximum 32 stereo frames. */
void ric_clouds_process(int16_t *input_interleaved, int16_t *output_interleaved, uint32_t frames);
/* Single UI/main-loop writer; audio-block reader applies a coherent snapshot.
 * Returns 0 on acceptance, -1 for a null pointer or invalid value. */
int32_t ric_clouds_set_params(const ric_clouds_params_t *params);
int32_t ric_clouds_get_params(ric_clouds_params_t *params);

#ifdef __cplusplus
}
#endif
#endif
