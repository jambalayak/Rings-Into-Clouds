/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS C ABI.
 *
 * This translation unit owns one five-model Rings instance and one stock
 * stereo Clouds instance. The opt-in CPU1 runtime constructs and initialises
 * them from main context before audio_init(); the link anchor also retains
 * their objects, buffers and processing entry points. */
#include <stdint.h>
#include <stddef.h>
#include <new>

#ifndef FELUCCA_RIC_RINGS_ONLY
#define FELUCCA_RIC_RINGS_ONLY 0
#endif
#ifndef RIC_RINGS_ONLY
#define RIC_RINGS_ONLY FELUCCA_RIC_RINGS_ONLY
#endif

#include "rings_clouds_abi.h"
#include "rings_stereo_reverb.h"
#include "rings_product_config.h"
#include "rings_event_transaction_storage.h"
#include "rings_lane_command_dispatch.h"
#include "rings_owner_stream_bridge.h"
#include "rings_cpu1_dispatch.h"  /* compile-only: disabled CPU1 caller contract; no live callsite */
#include "rings_audio_q15_overlay.h"  /* compile-only: no-extra-storage post-mix Q15 view */
#include "rings_clouds_stereo_stage.h"  /* compile-only: disabled Rings-only Clouds staging */
#include "rings_parameter_adapter.h"
#include "rings_rate_adapter.h"
#include "rings_audio_consumer.h"
#include "rings_stereo_scratch.h"

/* Generated product configuration must not override the explicit strict
 * target-link profile used by the diagnostic build. */
#if defined(RIC_RINGS_ONLY_LINK_PROFILE) && RIC_RINGS_ONLY_LINK_PROFILE
#undef RIC_RINGS_ONLY
#define RIC_RINGS_ONLY 1
#elif defined(FELUCCA_RIC_RINGS_ONLY) && FELUCCA_RIC_RINGS_ONLY
#undef RIC_RINGS_ONLY
#define RIC_RINGS_ONLY 1
#endif

#include "rings/dsp/part.h"
#include "rings/dsp/strummer.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"

/* Reassert after all product/upstream headers: the strict link profile must
 * exclude Clouds code even if a later header supplies a default macro. */
#if defined(RIC_RINGS_ONLY_LINK_PROFILE) && RIC_RINGS_ONLY_LINK_PROFILE
#undef RIC_RINGS_ONLY
#define RIC_RINGS_ONLY 1
#elif defined(FELUCCA_RIC_RINGS_ONLY) && FELUCCA_RIC_RINGS_ONLY
#undef RIC_RINGS_ONLY
#define RIC_RINGS_ONLY 1
#endif

static_assert(static_cast<uint32_t>(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) + 1u ==
              RIC_RINGS_PRODUCT_MODEL_COUNT,
              "product model validation must match the pinned Rings enum");
#if !RIC_RINGS_ONLY
#include "clouds/dsp/granular_processor.h"
#include "clouds/dsp/frame.h"

/* Typed views for the existing maximum-size interleaved Clouds Q15 buffers.
 * Placement-constructing these scalar wrappers begins the member-array
 * lifetimes without relying on target placement operator new[]. */
struct ric_clouds_frame_storage_t {
    clouds::ShortFrame frames[clouds::kMaxBlockSize];
};
typedef ric_stereo_q15_buffer_t ric_clouds_sample_storage_t;
static_assert(sizeof(ric_clouds_frame_storage_t) ==
              2u * clouds::kMaxBlockSize * sizeof(int16_t),
              "Clouds frame storage must fit the existing Q15 block buffer");
static_assert(sizeof(ric_clouds_sample_storage_t) ==
              sizeof(ric_clouds_frame_storage_t),
              "Clouds Q15 storage views must be the same size");
static_assert(alignof(ric_clouds_sample_storage_t) ==
              alignof(ric_clouds_frame_storage_t),
              "Clouds Q15 storage views must have matching alignment");
static_assert(alignof(ric_clouds_frame_storage_t) <= alignof(int16_t),
              "Clouds frame storage must fit the Q15 buffer alignment");
#endif

extern "C" {

__attribute__((used, section(".pool"), aligned(16)))
ric_stereo_reverb_t ric_stereo_reverb_storage;
/* Static CPU1 owner-stream backing. ric_audio_consumer_init() initialises it
 * after CPU2 startup and before the audio interrupt is enabled. */
__attribute__((used, aligned(8)))
ric::rings_event::OwnerStream ric_owner_stream_storage;
__attribute__((section(".pool"), aligned(4), used))
ric::rings_event::PendingVoiceCommand ric_owner_stream_pending_overflow[
    RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY];
__attribute__((used, section(".pool"), aligned(16)))
int32_t ric_rings_stereo_mid_scratch[RIC_RINGS_STEREO_SCRATCH_FRAMES];
__attribute__((used, section(".pool"), aligned(16)))
int32_t ric_rings_stereo_side_scratch[RIC_RINGS_STEREO_SCRATCH_FRAMES];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_rings_part_storage[sizeof(rings::Part)];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_rings_strummer_storage[sizeof(rings::Strummer)];
#if !RIC_RINGS_ONLY
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_processor_storage[sizeof(clouds::GranularProcessor)];

/* Stereo spectral/WSOLA-safe profile: 106,432 B large buffer = 53,056 B
 * recording channel + the pinned 53,376 B workspace; 53,056 B small buffer is
 * the second recording channel. The workspace covers the diffuser (8,192 B),
 * reverb (32,768 B), correlator (1,560 B), and pitch shifter (8,192 B), with
 * alignment margin. Each channel supports two Spectral magnitude histories plus
 * phase storage (one fewer history than the original 65,408 B/channel profile).
 * This explicit quality compromise retains approximately 0.829 s per channel
 * at 32 kHz; no DSP algorithm or sample rate is changed. */
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_large_buffer[106432];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_small_buffer[53056];
#endif
}

static uint8_t ric_dsp_constructed;
static uint8_t ric_audio_consumer_ready;
static ric_rings_performance_t ric_audio_performance;
static ric_rings_patch_t ric_audio_patch;
static ric::rings_event::OwnerStreamOps ric_audio_owner_ops;

static uint8_t ric_dsp_initialised;
static volatile uintptr_t ric_audio_consumer_storage_anchor;

/* Current configured lane count for the single Rings audio consumer. */
static uint32_t ric_rings_polyphony = rings::kMaxPolyphony;

#if !RIC_RINGS_ONLY
static clouds::GranularProcessor *clouds_processor();

/* Atomic parameter mailbox. A sequence counter makes each audio-block read
 * coherent; the ISR attempts once and skips an update if the UI is writing. */
static volatile uint32_t ric_clouds_param_seq;
static volatile uint32_t ric_clouds_param_bits[12];
static ric_clouds_params_t ric_clouds_applied = {
    0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f,
    0u, RIC_CLOUDS_MODE_GRANULAR, 0u
};

static uint32_t ric_float_bits(float value)
{
    union { float f; uint32_t u; } bits;
    bits.f = value;
    return bits.u;
}
static float ric_bits_float(uint32_t value)
{
    union { float f; uint32_t u; } bits;
    bits.u = value;
    return bits.f;
}
static void ric_clouds_apply_pending(uint32_t prepare_mode)
{
    uint32_t before = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before & 1u)
        return;
    ric_clouds_params_t p;
    float *v = &p.position;
    for (uint32_t i = 0; i < 9u; ++i)
        v[i] = ric_bits_float(__atomic_load_n(&ric_clouds_param_bits[i], __ATOMIC_RELAXED));
    p.freeze = __atomic_load_n(&ric_clouds_param_bits[9], __ATOMIC_RELAXED);
    p.playback_mode = __atomic_load_n(&ric_clouds_param_bits[10], __ATOMIC_RELAXED);
    p.bypass = __atomic_load_n(&ric_clouds_param_bits[11], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u))
        return;
    clouds::Parameters *dsp = clouds_processor()->mutable_parameters();
    dsp->position = p.position;
    dsp->size = p.size;
    dsp->pitch = p.pitch;
    dsp->density = p.density;
    dsp->texture = p.texture;
    dsp->dry_wet = p.dry_wet;
    dsp->stereo_spread = p.stereo_spread;
    dsp->feedback = p.feedback;
    dsp->reverb = p.reverb;
    clouds_processor()->set_freeze(p.freeze != 0u);
    clouds_processor()->set_bypass(p.bypass != 0u);
    if (prepare_mode) {
        clouds_processor()->set_playback_mode(
            static_cast<clouds::PlaybackMode>(p.playback_mode));
    }
    ric_clouds_applied = p;
}
#endif

static rings::Part *rings_part()
{
    return reinterpret_cast<rings::Part *>(ric_rings_part_storage);
}

static rings::Strummer *rings_strummer()
{
    return reinterpret_cast<rings::Strummer *>(ric_rings_strummer_storage);
}

#if !RIC_RINGS_ONLY
static clouds::GranularProcessor *clouds_processor()
{
    return reinterpret_cast<clouds::GranularProcessor *>(ric_clouds_processor_storage);
}
#endif

extern "C" int32_t ric_dsp_construct(void)
{
    if (!ric_dsp_constructed) {
        new (ric_rings_part_storage) rings::Part();
        new (ric_rings_strummer_storage) rings::Strummer();
#if !RIC_RINGS_ONLY
        new (ric_clouds_processor_storage) clouds::GranularProcessor();
#endif
        ric_dsp_constructed = 1;
    }
    return 0;
}

extern "C" int32_t ric_dsp_init(uint32_t sample_rate_hz, uint32_t inter_onset_us)
{
    if (ric_dsp_construct() != 0 || !sample_rate_hz)
        return -1;
    rings_part()->Init(); /* product overlay removes the legacy reverb member and model */
    rings_strummer()->Init(static_cast<float>(inter_onset_us) * 0.000001f,
                           static_cast<float>(sample_rate_hz));
#if !RIC_RINGS_ONLY
    clouds_processor()->Init(ric_clouds_large_buffer, sizeof ric_clouds_large_buffer,
                             ric_clouds_small_buffer, sizeof ric_clouds_small_buffer);
#endif
    ric_stereo_reverb_init(&ric_stereo_reverb_storage);
    ric_dsp_initialised = 1;
    return 0;
}

extern "C" int32_t ric_audio_consumer_init(void)
{
    if (ric_audio_consumer_ready)
        return 0;
    if (ric_dsp_init(RIC_RATE_RINGS_HZ, 0u) != 0 ||
        ric_rings_set_model(0u) != 0 ||
        ric_rings_set_polyphony(4u) != 0)
        return -1;

    ric_rings_parameter_defaults(&ric_audio_performance, &ric_audio_patch);
    ric::rings_event::OwnerStreamBindAbi(&ric_audio_owner_ops);
    if (!ric::rings_event::OwnerStreamInit(
            &ric_owner_stream_storage, 4u, ric_owner_stream_pending_overflow))
        return -1;

#if !RIC_RINGS_ONLY
#if defined(FELUCCA_RIC_CLOUDS_DIAG_BYPASS) && FELUCCA_RIC_CLOUDS_DIAG_BYPASS
    /* Diagnostic-only isolation: preserve the Clouds processor and all modes,
     * but start dry so Harbour can measure Rings + reverb without Granular cost. */
    const uint32_t clouds_startup_bypass = 1u;
#else
    const uint32_t clouds_startup_bypass = 0u;
#endif
    const ric_clouds_params_t clouds_defaults = {
        0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f,
        0.0f, 0.0f, 0u, RIC_CLOUDS_MODE_GRANULAR, clouds_startup_bypass
    };
    if (ric_clouds_set_params(&clouds_defaults) != 0)
        return -1;
    ric_clouds_prepare(); /* main context only: mode/buffer preparation */
#endif
    ric_audio_consumer_ready = 1u;
    return 0;
}

extern "C" int32_t ric_audio_consumer_process(
    const float *input, uint32_t input_frames,
    const float **rings_out, const float **rings_aux,
    uint32_t *output_frames, uint32_t *rings_active)
{
    if (rings_out) *rings_out = 0;
    if (rings_aux) *rings_aux = 0;
    if (output_frames) *output_frames = 0u;
    if (rings_active) *rings_active = 0u;
    if (!ric_audio_consumer_ready || !rings_out || !rings_aux ||
        !output_frames || !rings_active)
        return -1;

    const int32_t returned = ric::rings_event::OwnerStreamProcess(
        &ric_owner_stream_storage, &ric_audio_owner_ops,
        &ric_audio_performance, &ric_audio_patch, input, input_frames,
        &ric_rings_event_storage, RIC_RINGS_OWNER_STREAM_MAX_OUTPUT);
    if (returned < 0)
        return -1;

    *rings_out = ric_rings_event_storage.workspace.rings_out;
    *rings_aux = ric_rings_event_storage.workspace.rings_aux;
    *output_frames = static_cast<uint32_t>(returned);
    *rings_active = ric::rings_event::OwnerStreamHasActiveOutput(
        &ric_owner_stream_storage) ? 1u : 0u;
    return 0;
}

extern "C" uint32_t ric_audio_consumer_faulted(void)
{
    return ric_owner_stream_storage.faulted ? 1u : 0u;
}

extern "C" int32_t ric_rings_set_model(uint32_t model)
{
    if (!ric_dsp_initialised || !ric_rings_product_model_supported(model))
        return -1;
    rings_part()->set_model(static_cast<rings::ResonatorModel>(model));
    return 0;
}

extern "C" int32_t ric_rings_set_polyphony(uint32_t polyphony)
{
    if (!ric_dsp_initialised || !ric_rings_product_polyphony_supported(polyphony))
        return -1;
    rings_part()->set_polyphony(static_cast<int32_t>(polyphony));
    ric_rings_polyphony = polyphony;
    return 0;
}

static bool ric_rings_valid_performance(const ric_rings_performance_t *state)
{
    if (!state || state->strum > 1u || state->internal_exciter > 1u ||
        state->internal_strum > 1u || state->internal_note > 1u ||
        state->chord < 0 || state->chord >= rings::kNumChords)
        return false;
    const float values[] = {state->tonic, state->note, state->fm};
    for (uint32_t i = 0; i < 3u; ++i)
        if (!(values[i] == values[i]) || values[i] > 1000000.0f || values[i] < -1000000.0f)
            return false;
    return true;
}

static bool ric_rings_valid_patch(const ric_rings_patch_t *patch)
{
    if (!patch)
        return false;
    const float values[] = {patch->structure, patch->brightness,
                            patch->damping, patch->position};
    for (uint32_t i = 0; i < 4u; ++i)
        if (!(values[i] == values[i]) || values[i] < 0.0f || values[i] > 1.0f)
            return false;
    return true;
}

extern "C" int32_t ric_rings_validate_stream_inputs(
    const ric_rings_performance_t *performance_state, const ric_rings_patch_t *patch)
{
    return ric_dsp_initialised && ric_rings_valid_performance(performance_state) &&
           ric_rings_valid_patch(patch) ? 0 : -1;
}

static rings::PerformanceState ric_rings_to_cpp(const ric_rings_performance_t& state)
{
    rings::PerformanceState result = {};
    result.strum = state.strum != 0u;
    result.internal_exciter = state.internal_exciter != 0u;
    result.internal_strum = state.internal_strum != 0u;
    result.internal_note = state.internal_note != 0u;
    result.tonic = state.tonic;
    result.note = state.note;
    result.fm = state.fm;
    result.chord = state.chord;
    return result;
}

static rings::Patch ric_rings_to_cpp(const ric_rings_patch_t& patch)
{
    rings::Patch result = {};
    result.structure = patch.structure;
    result.brightness = patch.brightness;
    result.damping = patch.damping;
    result.position = patch.position;
    return result;
}

extern "C" int32_t ric_rings_strummer_process(const float *exciter, uint32_t frames,
                                                ric_rings_performance_t *performance_state)
{
    if (!ric_dsp_initialised || !exciter || !ric_rings_valid_performance(performance_state) ||
        frames > rings::kMaxOnsetBlockSize)
        return -1;
    rings::PerformanceState state = ric_rings_to_cpp(*performance_state);
    rings_strummer()->Process(exciter, frames, &state);
    performance_state->strum = state.strum ? 1u : 0u;
    performance_state->internal_exciter = state.internal_exciter ? 1u : 0u;
    performance_state->internal_strum = state.internal_strum ? 1u : 0u;
    performance_state->internal_note = state.internal_note ? 1u : 0u;
    performance_state->tonic = state.tonic;
    performance_state->note = state.note;
    performance_state->fm = state.fm;
    performance_state->chord = state.chord;
    return 0;
}

/* Single audio-consumer workspace. This bridge is single-writer/single-caller,
 * matching the firmware's one Rings render stream; no heap allocation. */
static ric::rings_event::LaneCommandSchedule ric_owner_schedule;

extern "C" int32_t ric_rings_process_voice_commands(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_voice_command_t *commands, uint32_t command_count)
{
    if (!ric_dsp_initialised ||
        !ric_rings_valid_performance(performance_state) ||
        !ric_rings_valid_patch(patch) || !input || !out || !aux ||
        frames == 0u || frames > rings::kMaxBlockSize ||
        command_count > ric::rings_event::kLaneDispatchMaxCommands ||
        (command_count && !commands))
        return -1;

    ric::rings_event::VoiceCommand native_commands[
        ric::rings_event::kLaneDispatchMaxCommands] = {};
    for (uint32_t i = 0; i < command_count; ++i) {
        const ric_rings_voice_command_t& in = commands[i];
        if (in.reserved[0] || in.reserved[1] || in.trigger_mask ||
            in.kind < ric::rings_event::kVoiceCommandNoteOn ||
            in.kind > ric::rings_event::kVoiceCommandRetrigger)
            return -1;
        ric::rings_event::VoiceCommand& out_command = native_commands[i];
        out_command.sample_offset = in.sample_offset;
        out_command.owner_id = in.owner_id;
        out_command.kind = in.kind;
        out_command.source = in.source;
        out_command.voice = in.voice;
        out_command.note = in.note;
        out_command.velocity = in.velocity;
        out_command.trigger_mask = in.trigger_mask;
        out_command.batch_index = in.batch_index;
        out_command.batch_count = in.batch_count;
        out_command.batch_kind = in.batch_kind;
        out_command.reset_before_note_on = in.reset_before_note_on;
    }

    if (!ric::rings_event::BuildLaneCommandSchedule(
            static_cast<uint8_t>(ric_rings_polyphony),
            command_count ? native_commands : NULL,
            command_count, &ric_owner_schedule) ||
        ric_owner_schedule.global_count != 0u)
        return -1;

    const rings::PerformanceState state =
        ric_rings_to_cpp(*performance_state);
    const rings::Patch product_patch = ric_rings_to_cpp(*patch);
    return rings_part()->ProcessWithVoiceCommands(
        state, product_patch, input, out, aux, frames,
        ric_owner_schedule) ? 0 : -1;
}

extern "C" int32_t ric_rings_voice_tail_energy(uint32_t voice, double *energy)
{
    if (!ric_dsp_initialised || !energy ||
        voice >= ric_rings_polyphony)
        return -1;
    *energy = rings_part()->VoiceTailEnergy(static_cast<int32_t>(voice));
    return 0;
}

extern "C" int32_t ric_rings_voice_tail_drained(uint32_t voice,
                                                  uint32_t *drained)
{
    if (!ric_dsp_initialised || !drained ||
        voice >= ric_rings_polyphony)
        return -1;
    *drained = rings_part()->VoiceTailDrained(static_cast<int32_t>(voice))
        ? 1u : 0u;
    return 0;
}

extern "C" int32_t ric_rings_process_events(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_strum_event_t *events, uint32_t event_count)
{
    if (!ric_dsp_initialised || !ric_rings_valid_performance(performance_state) ||
        !ric_rings_valid_patch(patch) || !input || !out || !aux ||
        frames == 0u || frames > rings::kMaxBlockSize || event_count > 2u ||
        (event_count && !events))
        return -1;
    rings::StrumEvent native_events[2] = {};
    for (uint32_t i = 0; i < event_count; ++i) {
        if (events[i].reserved || !events[i].source_mask ||
            (events[i].source_mask & ~3u) || events[i].sample_offset >= frames ||
            (i && events[i].sample_offset <= events[i - 1u].sample_offset))
            return -1;
        native_events[i].sample_offset = events[i].sample_offset;
        native_events[i].source_mask = events[i].source_mask;
    }
    const rings::PerformanceState state = ric_rings_to_cpp(*performance_state);
    const rings::Patch product_patch = ric_rings_to_cpp(*patch);
    return rings_part()->ProcessWithStrumEvents(
        state, product_patch, input, out, aux, frames,
        event_count ? native_events : NULL, event_count) ? 0 : -1;
}

extern "C" int32_t ric_rings_process(const ric_rings_performance_t *performance_state,
                                      const ric_rings_patch_t *patch,
                                      const float *input, float *out, float *aux, uint32_t frames)
{
    return ric_rings_process_events(performance_state, patch, input, out, aux,
                                    frames, NULL, 0u);
}

#if !RIC_RINGS_ONLY
extern "C" void ric_clouds_prepare(void)
{
    if (ric_dsp_initialised) {
        ric_clouds_apply_pending(1u);
        clouds_processor()->Prepare();
    }
}

extern "C" void ric_clouds_process(ric_stereo_q15_buffer_t *input,
                                    ric_stereo_q15_buffer_t *output, uint32_t frames)
{
    if (!ric_dsp_initialised || !input || !output ||
        !frames || frames > clouds::kMaxBlockSize)
        return;
    const uintptr_t input_address = reinterpret_cast<uintptr_t>(input);
    const uintptr_t output_address = reinterpret_cast<uintptr_t>(output);
    const uintptr_t bytes = sizeof(ric_stereo_q15_buffer_t);
    if (input != output &&
        ((input_address <= output_address && output_address - input_address < bytes) ||
         (output_address < input_address && input_address - output_address < bytes)))
        return;  // exact alias is supported; partial overlap is not.

    /* Replace the existing fixed-capacity Q15 buffer object with a typed
     * ShortFrame wrapper, then restore the exact original buffer type. This
     * preserves the caller's pointer to the workspace member across the view
     * change; no placement array-new or additional storage is required. */
    void *input_storage = static_cast<void *>(input);
    void *output_storage = static_cast<void *>(output);
    ric_clouds_frame_storage_t *input_view =
        ::new (input_storage) ric_clouds_frame_storage_t;
    ric_clouds_frame_storage_t *output_view = input_view;
    if (input != output)
        output_view = ::new (output_storage) ric_clouds_frame_storage_t;

    ric_clouds_apply_pending(0u);
    if (clouds_processor()->bypass()) {
        /* Exact in-place bypass is already dry; do not call Clouds' memcpy
         * bypass path with overlapping source/destination ranges. */
        if (input != output) {
            for (uint32_t i = 0u; i < frames; ++i)
                output_view->frames[i] = input_view->frames[i];
        }
    } else {
        clouds_processor()->Process(input_view->frames, output_view->frames, frames);
    }

    if (input != output)
        (void)::new (output_storage) ric_clouds_sample_storage_t;
    (void)::new (input_storage) ric_clouds_sample_storage_t;
}
extern "C" int32_t ric_clouds_set_params(const ric_clouds_params_t *params)
{
    if (!params)
        return -1;
    const float values[] = {params->position, params->size, params->pitch,
        params->density, params->texture, params->dry_wet,
        params->stereo_spread, params->feedback, params->reverb};
    for (uint32_t i = 0; i < 9u; ++i)
        if (!(values[i] == values[i]) || values[i] > 1000000.0f || values[i] < -1000000.0f)
            return -1;
    if (params->playback_mode >= RIC_CLOUDS_MODE_COUNT || params->bypass > 1u)
        return -1;
    uint32_t seq = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_RELAXED);
    if (seq & 1u)
        ++seq;
    __atomic_store_n(&ric_clouds_param_seq, seq + 1u, __ATOMIC_RELEASE);
    for (uint32_t i = 0; i < 9u; ++i)
        __atomic_store_n(&ric_clouds_param_bits[i], ric_float_bits(values[i]), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[9], params->freeze ? 1u : 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[10], params->playback_mode, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[11], params->bypass, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_seq, seq + 2u, __ATOMIC_RELEASE);
    return 0;
}

extern "C" int32_t ric_clouds_get_params(ric_clouds_params_t *params)
{
    if (!params)
        return -1;
    uint32_t before = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before & 1u)
        return -1;
    float *v = &params->position;
    for (uint32_t i = 0; i < 9u; ++i)
        v[i] = ric_bits_float(__atomic_load_n(&ric_clouds_param_bits[i], __ATOMIC_RELAXED));
    params->freeze = __atomic_load_n(&ric_clouds_param_bits[9], __ATOMIC_RELAXED);
    params->playback_mode = __atomic_load_n(&ric_clouds_param_bits[10], __ATOMIC_RELAXED);
    params->bypass = __atomic_load_n(&ric_clouds_param_bits[11], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    return before == after && !(after & 1u) ? 0 : -1;
}

#endif

extern "C" int32_t ric_reverb_set_params(uint16_t feedback_q15, uint16_t damping_q15,
                                         uint16_t mix_q15, uint32_t bypass)
{
    if (!ric_dsp_initialised)
        return -1;
    return ric_stereo_reverb_set_params(&ric_stereo_reverb_storage,
        feedback_q15, damping_q15, mix_q15, bypass);
}

extern "C" int32_t ric_reverb_process(const int16_t *input, int16_t *output, uint32_t frames)
{
    if (!ric_dsp_initialised)
        return -1;
    return ric_stereo_reverb_process(&ric_stereo_reverb_storage, input, output, frames);
}

extern "C" void ric_reverb_clear(void)
{
    if (ric_dsp_initialised)
        ric_stereo_reverb_clear(&ric_stereo_reverb_storage);
}

extern "C" uint32_t ric_reverb_tail_active(void)
{
    return ric_dsp_initialised ?
        ric_stereo_reverb_tail_active(&ric_stereo_reverb_storage) : 0u;
}

extern "C" uint32_t ric_dsp_abi_version(void)
{
    return 0x00010003u;
}

extern "C" void ric_dsp_get_sizes(ric_dsp_sizes_t *sizes)
{
    if (!sizes)
        return;
    sizes->rings_part_bytes = sizeof(rings::Part);
    sizes->rings_strummer_bytes = sizeof(rings::Strummer);
    sizes->reverb_state_bytes = sizeof ric_stereo_reverb_storage;
    /* Keep the CPU1 owner-stream reservation and stereo scratch rooted. */
    ric_audio_consumer_storage_anchor =
        reinterpret_cast<uintptr_t>(&ric_owner_stream_storage) ^
        reinterpret_cast<uintptr_t>(ric_owner_stream_pending_overflow) ^
        reinterpret_cast<uintptr_t>(&ric_rings_event_storage) ^
        reinterpret_cast<uintptr_t>(&ric_rings_stereo_mid_scratch[0]) ^
        reinterpret_cast<uintptr_t>(&ric_rings_stereo_side_scratch[0]);
#if RIC_RINGS_ONLY
    sizes->clouds_processor_bytes = 0u;
    sizes->clouds_large_buffer_bytes = 0u;
    sizes->clouds_small_buffer_bytes = 0u;
#else
    sizes->clouds_processor_bytes = sizeof(clouds::GranularProcessor);
    sizes->clouds_large_buffer_bytes = sizeof ric_clouds_large_buffer;
    sizes->clouds_small_buffer_bytes = sizeof ric_clouds_small_buffer;
#endif
}

/* Keep all exported entry points live if section garbage collection is enabled
 * by a later linker change. The C boot call reads this table through the anchor. */
typedef void (*ric_root_fn)(void);
static ric_root_fn const volatile ric_dsp_code_roots[]
    __attribute__((used, section(".rodata.ric_dsp_roots"))) = {
        reinterpret_cast<ric_root_fn>(&ric_dsp_construct),
        reinterpret_cast<ric_root_fn>(&ric_dsp_init),
        reinterpret_cast<ric_root_fn>(&ric_rings_set_model),
        reinterpret_cast<ric_root_fn>(&ric_rings_set_polyphony),
        reinterpret_cast<ric_root_fn>(&ric_rings_strummer_process),
        reinterpret_cast<ric_root_fn>(&ric_rings_process),
        reinterpret_cast<ric_root_fn>(&ric_rings_process_events),
        reinterpret_cast<ric_root_fn>(&ric_rings_process_voice_commands),
        reinterpret_cast<ric_root_fn>(&ric_rings_voice_tail_energy),
        reinterpret_cast<ric_root_fn>(&ric_rings_voice_tail_drained),
#if !RIC_RINGS_ONLY
        reinterpret_cast<ric_root_fn>(&ric_clouds_prepare),
        reinterpret_cast<ric_root_fn>(&ric_clouds_process),
        reinterpret_cast<ric_root_fn>(&ric_clouds_set_params),
        reinterpret_cast<ric_root_fn>(&ric_clouds_get_params),
#endif
        reinterpret_cast<ric_root_fn>(&ric_dsp_get_sizes),
        reinterpret_cast<ric_root_fn>(&ric_reverb_set_params),
        reinterpret_cast<ric_root_fn>(&ric_reverb_process),
        reinterpret_cast<ric_root_fn>(&ric_reverb_clear),
        reinterpret_cast<ric_root_fn>(&ric_reverb_tail_active)
    };

extern "C" uint32_t ric_dsp_link_anchor(void)
{
    uintptr_t roots = reinterpret_cast<uintptr_t>(&ric_dsp_code_roots[0]);
    uintptr_t part = reinterpret_cast<uintptr_t>(ric_rings_part_storage);
    uintptr_t strummer = reinterpret_cast<uintptr_t>(ric_rings_strummer_storage);
    uintptr_t reverb = reinterpret_cast<uintptr_t>(&ric_stereo_reverb_storage);
#if RIC_RINGS_ONLY
    uintptr_t transaction = reinterpret_cast<uintptr_t>(&ric_rings_event_transaction_storage);
    return static_cast<uint32_t>(roots ^ part ^ strummer ^ reverb ^ transaction ^
        sizeof(rings::Part) ^ sizeof(rings::Strummer) ^
        sizeof(ric_rings_event_transaction_storage) ^ sizeof(ric_stereo_reverb_storage));
#else
    uintptr_t processor = reinterpret_cast<uintptr_t>(ric_clouds_processor_storage);
    uintptr_t large = reinterpret_cast<uintptr_t>(ric_clouds_large_buffer);
    uintptr_t small = reinterpret_cast<uintptr_t>(ric_clouds_small_buffer);
    return static_cast<uint32_t>(roots ^ part ^ strummer ^ reverb ^ processor ^ large ^ small ^
        sizeof(rings::Part) ^ sizeof(rings::Strummer) ^ sizeof(clouds::GranularProcessor) ^ sizeof(ric_stereo_reverb_storage));
#endif
}
