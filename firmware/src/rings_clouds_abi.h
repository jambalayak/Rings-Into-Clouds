/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: stable C boundary for the pinned Mutable Instruments DSP.
 * DSP types remain private to the C++ implementation. The opt-in firmware
 * runtime attaches the C entry points to the CPU1 audio path. */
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

/* Stable additive owner-addressed command ABI (v1). A reset marker is valid
 * only on NOTE_ON and is applied at its exact sample within the render chunk.
 * PITCH=5 retunes one existing active sequencer owner, with zero velocity,
 * trigger/reset and single NOTE_GROUP member. PITCH precedes coincident lane
 * triggers, never allocates or excites, and cannot target released/manual owners.
 * Native kind 4 remains STRUM, distinct from producer-group PITCH=4. */
enum {
    RIC_RINGS_ABI_NOTE_ON = 1u,
    RIC_RINGS_ABI_NOTE_OFF = 2u,
    RIC_RINGS_ABI_RETRIGGER = 3u,
    RIC_RINGS_ABI_PITCH = 5u,
    RIC_RINGS_ABI_SOURCE_MIDI = 1u,
    RIC_RINGS_ABI_SOURCE_KEYBOARD = 2u,
    RIC_RINGS_ABI_SOURCE_SEQUENCER = 3u,
    RIC_RINGS_ABI_SOURCE_ARPEGGIATOR = 4u,
    RIC_RINGS_ABI_BATCH_NOTE_GROUP = 1u,
    RIC_RINGS_ABI_BATCH_STRUM = 2u,
    RIC_RINGS_ABI_BATCH_RELEASE_ALL = 3u,
    RIC_RINGS_ABI_BATCH_MIDI_RELEASE = 4u
};
typedef struct {
    uint16_t sample_offset;
    uint16_t owner_id;
    uint8_t kind;
    uint8_t source;
    uint8_t voice;
    uint8_t note;
    uint8_t velocity;
    uint8_t trigger_mask;
    uint8_t batch_index;
    uint8_t batch_count;
    uint8_t batch_kind;
    uint8_t reset_before_note_on;
    uint8_t reserved[2];
} ric_rings_voice_command_t;

/* Render one bounded Rings chunk (1..24 frames) with up to 64
 * lane-addressed owner commands. Reset markers are applied at their exact
 * NOTE_ON sample; global STRUM commands are rejected. */
int32_t ric_rings_process_voice_commands(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_voice_command_t *commands, uint32_t command_count);
int32_t ric_rings_voice_tail_energy(uint32_t voice, double *energy);
int32_t ric_rings_voice_tail_drained(uint32_t voice, uint32_t *drained);

/* Pure preflight used before advancing converter/DSP state. */
int32_t ric_rings_validate_stream_inputs(const ric_rings_performance_t *performance_state,
                                         const ric_rings_patch_t *patch);

typedef enum {
    RIC_CLOUDS_MODE_GRANULAR = 0,
    RIC_CLOUDS_MODE_STRETCH = 1,
    RIC_CLOUDS_MODE_LOOPING_DELAY = 2,
    RIC_CLOUDS_MODE_SPECTRAL = 3,
    RIC_CLOUDS_MODE_COUNT = 4
} ric_clouds_mode_t;

typedef struct {
    float position, size, pitch, density, texture, dry_wet;
    float stereo_spread, feedback, reverb;
    uint32_t freeze;
    uint32_t playback_mode;
    uint32_t bypass;
} ric_clouds_params_t;

/* Explicit maximum-size interleaved Q15 buffer used at the post-mix effect
 * boundary. Its wrapper type remains stable across Clouds frame-view changes. */
#define RIC_CLOUDS_MAX_BLOCK_FRAMES 32u
typedef struct {
    int16_t samples[2u * RIC_CLOUDS_MAX_BLOCK_FRAMES];
} ric_stereo_q15_buffer_t;

typedef struct {
    uint32_t rings_part_bytes;
    uint32_t rings_strummer_bytes;
    uint32_t clouds_processor_bytes;
    uint32_t clouds_large_buffer_bytes;
    uint32_t clouds_small_buffer_bytes;
    uint32_t reverb_state_bytes;
} ric_dsp_sizes_t;

/* Called by the firmware boot path only to root the linked DSP code and storage.
 * It does not construct, initialise, prepare or process either processor. */
uint32_t ric_dsp_link_anchor(void);
uint32_t ric_dsp_abi_version(void);
void ric_dsp_get_sizes(ric_dsp_sizes_t *sizes);
/* Optional independent stereo reverb node. Q15 controls are raw bounded
 * feedback/damping/mix coefficients. Bypass preserves the running tail. */
int32_t ric_reverb_set_params(uint16_t feedback_q15, uint16_t damping_q15,
                              uint16_t mix_q15, uint32_t bypass);
int32_t ric_reverb_process(const int16_t *input, int16_t *output, uint32_t frames);
/* Wet-only shared send return; bypass produces silence. */
int32_t ric_reverb_process_wet(const int16_t *input, int16_t *output, uint32_t frames);
/* Independent post-track send levels, Q15 0..32767. One atomic pair
 * is published by the UI and sampled once per mixer block. */
int32_t ric_reverb_set_sends(uint32_t rings_q15, uint32_t drums_q15);
uint32_t ric_reverb_get_sends(void); /* Rings low 16 bits, Drums high 16 bits. */
void ric_reverb_clear(void);
uint32_t ric_reverb_tail_active(void);

/* Explicit lifecycle and processing entry points. The opt-in RIC runtime
 * constructs/initialises them from main context before audio_init(). */
int32_t ric_dsp_construct(void);
int32_t ric_dsp_init(uint32_t sample_rate_hz, uint32_t inter_onset_us);
/* Product selectors: five Rings models (0..4) and polyphony 1, 2 or 4 only.
 * Return 0 on acceptance, -1 before changing DSP state on invalid input. */
int32_t ric_rings_set_model(uint32_t model);
int32_t ric_rings_set_polyphony(uint32_t polyphony);
/* Main-loop writer / audio-block reader. Patch and performance values apply at
 * the next block; model changes wait until all owned voices, tails and pending
 * owner commands have drained. */
int32_t ric_rings_publish_controls(uint32_t model,
                                   const ric_rings_performance_t *performance_state,
                                   const ric_rings_patch_t *patch);
uint32_t ric_rings_get_model(void);
/* Strummer updates caller-owned performance state and accepts up to 141 converted
 * Rings-rate frames per call. Rings Part consumes that state in chunks of at most
 * 24 frames. Both reject invalid pointers/state/ranges/block sizes with -1. */
int32_t ric_rings_strummer_process(const float *exciter, uint32_t frames,
                                    ric_rings_performance_t *performance_state);
typedef struct {
    uint16_t sample_offset;
    uint8_t source_mask; /* bit 0 = T1, bit 1 = T3 */
    uint8_t reserved;
} ric_rings_strum_event_t;
/* Event-aware form of the Part renderer. Requires a non-empty Rings chunk
 * (maximum 24 frames) and at most two strictly increasing event offsets.
 * Coincident T1/T3 actions must be coalesced into one source_mask=3 event.
 * Invalid requests are rejected before DSP state or output buffers change. */
int32_t ric_rings_process_events(const ric_rings_performance_t *performance_state,
                                 const ric_rings_patch_t *patch,
                                 const float *input, float *out, float *aux,
                                 uint32_t frames,
                                 const ric_rings_strum_event_t *events,
                                 uint32_t event_count);
/* Owner-addressed renderer: 1..24 frames, at most 64 ordered commands.
 * The combined entry point also accepts up to two sample-positioned T1/T3
 * StrumEvents; each must match the sequencer one-shot owner pair. */
int32_t ric_rings_process_voice_commands(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_voice_command_t *commands, uint32_t command_count);
int32_t ric_rings_process_voice_commands_and_strum_events(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_voice_command_t *commands, uint32_t command_count,
    const ric_rings_strum_event_t *events, uint32_t event_count);
int32_t ric_rings_voice_tail_energy(uint32_t voice, double *energy);
int32_t ric_rings_voice_tail_drained(uint32_t voice, uint32_t *drained);
int32_t ric_rings_process(const ric_rings_performance_t *performance_state,
                          const ric_rings_patch_t *patch,
                          const float *input, float *out, float *aux, uint32_t frames);
void ric_clouds_prepare(void);
/* Buffers are fixed-capacity 32-frame Q15 objects. Exact in-place processing
 * is supported; partial overlap is rejected. The typed buffer object is restored
 * before return, so its samples member remains a valid int16_t array. */
void ric_clouds_process(ric_stereo_q15_buffer_t *input,
                        ric_stereo_q15_buffer_t *output, uint32_t frames);
/* Single UI/main-loop writer; audio-block reader applies a coherent parameter snapshot.
 * playback_mode changes take effect only when ric_clouds_prepare() is called from
 * the main loop; Prepare may clear/reconfigure large DSP buffers and must never run
 * in the audio interrupt. Bypass is applied at the next audio block.
 * Returns 0 on acceptance, -1 for a null pointer or invalid value. */
int32_t ric_clouds_set_params(const ric_clouds_params_t *params);
int32_t ric_clouds_get_params(ric_clouds_params_t *params);

#ifdef __cplusplus
}
#endif
#endif
