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

/* Stable additive owner-addressed command ABI (v1).
 * voice is the allocated lane index.
 * Commands must be globally ordered by nondecreasing sample_offset and
 * complete transaction batches must retain batch_index/count/kind.
 * reset_before_note_on is valid only on an allocator-confirmed stolen NOTE_ON.
 * The Part renderer preserves pre-event audio, then resets only that lane's
 * model-specific DSP histories at the exact sample_offset before the new note.
 * Only one reset marker per lane is accepted per render chunk.
 * PITCH=5 retunes one existing active sequencer owner at sample_offset, with
 * zero velocity, trigger_mask and reset, and a single NOTE_GROUP member.
 * It neither excites nor reallocates the lane. At coincident offsets PITCH
 * precedes NOTE_ON/RETRIGGER on that lane; released/manual owners are invalid.
 * Native kind 4 is STRUM, not the producer group's reserved PITCH=4.
 * Reserved bytes must be zero. This entry point rejects global STRUM commands:
 * producers expand each T1/T3 gesture to lane NOTE_ON then same-sample NOTE_OFF.
 * Struct is 16 bytes with explicit tail padding; no C++ DSP types cross the ABI. */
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
 * owner-addressed commands. Returns 0 on success, -1 on invalid input,
 * malformed/semantically invalid schedule, or uninitialised DSP. Rejection
 * is preflighted before Part DSP state or output buffers are changed. */
int32_t ric_rings_process_voice_commands(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_voice_command_t *commands, uint32_t command_count);

/* Per-lane tail status, queried by the audio consumer after rendering.
 * Energy is DSP-state sum-of-squares; drained is true only for an unowned
 * lane with no pending Plucker excitation and energy <= 1.0e-10.
 * Invalid lane/output or uninitialised DSP returns -1. These queries do not
 * mutate the allocator: caller marks a lane reusable only after drained=1. */
int32_t ric_rings_voice_tail_energy(uint32_t voice, double *energy);
int32_t ric_rings_voice_tail_drained(uint32_t voice, uint32_t *drained);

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
int32_t ric_rings_process(const ric_rings_performance_t *performance_state,
                          const ric_rings_patch_t *patch,
                          const float *input, float *out, float *aux, uint32_t frames);
void ric_clouds_prepare(void);
void ric_clouds_process(int16_t *input_interleaved, int16_t *output_interleaved, uint32_t frames);
/* Single UI/main-loop writer; audio-block reader applies a coherent snapshot.
 * Returns 0 on acceptance, -1 for a null pointer or invalid value. */
int32_t ric_clouds_set_params(const ric_clouds_params_t *params);
int32_t ric_clouds_get_params(ric_clouds_params_t *params);

#ifdef __cplusplus
}
#endif
#endif
