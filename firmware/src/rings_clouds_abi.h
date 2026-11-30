/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: stable C boundary for the pinned Mutable Instruments DSP.
 * DSP types remain private to the C++ implementation. No audio route is attached here. */
#ifndef RIC_RINGS_CLOUDS_ABI_H
#define RIC_RINGS_CLOUDS_ABI_H

#include <stdint.h>
#include "rings_project_codec.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Compare IEEE-754 binary32 values using integer bits. This avoids relying on
 * floating-point comparison helpers missing from the FM-1 target runtime. */
static inline int ric_float32_project_range(float value)
{
    union { float f; uint32_t u; } bits;
    uint32_t magnitude;
    bits.f = value;
    magnitude = bits.u & 0x7fffffffu;
    return (bits.u & 0x7f800000u) != 0x7f800000u &&
           magnitude <= 0x49742400u; /* 1,000,000.0f */
}

/* Raw upstream Clouds granular parameters. Values use the pinned Clouds DSP's
 * native float units; UI conversion/ranges are defined by the page layer. */
typedef struct {
    float position, size, pitch, density, texture, dry_wet;
    float stereo_spread, feedback, reverb;
    uint32_t freeze;
} ric_clouds_params_t;

enum {
    RIC_CLOUDS_MODE_GRANULAR = 0u,
    RIC_CLOUDS_MODE_STRETCH = 1u,
    RIC_CLOUDS_MODE_LOOPING_DELAY = 2u,
    RIC_CLOUDS_MODE_SPECTRAL = 3u,
    RIC_CLOUDS_MODE_COUNT = 4u
};

typedef struct {
    uint32_t mode;
    uint32_t bypass;
} ric_clouds_options_t;

/* One coherent snapshot of all Clouds project-facing controls. */
typedef struct {
    ric_clouds_params_t params;
    ric_clouds_options_t options;
} ric_clouds_state_t;

static inline int ric_clouds_options_valid(const ric_clouds_options_t *options)
{
    return options && options->mode < RIC_CLOUDS_MODE_COUNT &&
           options->bypass <= 1u;
}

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
int32_t ric_dsp_init(uint32_t sample_rate_hz, uint32_t inter_onset_us);
int32_t ric_rings_set_project_state(const ric_rings_project_state_t *state);
int32_t ric_rings_get_project_state(ric_rings_project_state_t *state);
void ric_rings_strummer_process(const float *exciter, uint32_t frames, void *performance_state);
void ric_rings_process(const void *performance_state, const void *patch,
                       const float *input, float *out, float *aux, uint32_t frames);
/* Main-loop only: applies pending controls/mode and performs upstream Prepare.
 * Call with audio processing excluded, before the next Clouds process block. */
void ric_clouds_prepare(void);
/* input_interleaved is the internal stereo Rings signal, not an external input.
 * Bounded audio-block operation; does not allocate or call Prepare. */
void ric_clouds_process(int16_t *input_interleaved, int16_t *output_interleaved, uint32_t frames);
/* Single UI/main-loop writer; audio-block reader applies a coherent snapshot.
 * Returns 0 on acceptance, -1 for a null pointer or invalid value. */
int32_t ric_clouds_set_params(const ric_clouds_params_t *params);
int32_t ric_clouds_get_params(ric_clouds_params_t *params);
/* Playback mode and bypass are applied at the next Clouds audio-block boundary.
 * Source is always the internal stereo Rings feed; quality is fixed to stock
 * 32 kHz / 16-bit stereo and is not a user-selectable option. */
int32_t ric_clouds_set_options(const ric_clouds_options_t *options);
int32_t ric_clouds_get_options(ric_clouds_options_t *options);
/* Project capture/apply uses one sequence lock for params, mode and bypass. */
int32_t ric_clouds_set_state(const ric_clouds_state_t *state);
int32_t ric_clouds_get_state(ric_clouds_state_t *state);

#ifdef __cplusplus
}
#endif
#endif
