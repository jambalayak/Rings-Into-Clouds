/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS C ABI.
 *
 * This translation unit reserves one five-model Rings instance and one stock
 * stereo Clouds instance. The boot anchor retains the objects, buffers and
 * processing entry points, but never constructs or runs the DSP. */
#include <stdint.h>
#include <stddef.h>
#include <new>

#include "rings_clouds_abi.h"
#include "rings_product_config.h"
#include "rings_event_transaction.h"

#ifndef RIC_RINGS_ONLY
#define RIC_RINGS_ONLY 0
#endif

#include "rings/dsp/part.h"
#include "rings/dsp/strummer.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"

static_assert(static_cast<uint32_t>(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) + 1u ==
              RIC_RINGS_PRODUCT_MODEL_COUNT,
              "product model validation must match the pinned Rings enum");
#if !RIC_RINGS_ONLY
#include "clouds/dsp/granular_processor.h"
#include "clouds/dsp/frame.h"
#endif

extern "C" {
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_rings_part_storage[sizeof(rings::Part)];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_rings_strummer_storage[sizeof(rings::Strummer)];
#if RIC_RINGS_ONLY
/* Reserved, zero-initialised RAM for the bounded event transaction. This is a
 * link/memory checkpoint only; producers and the audio consumer are not wired. */
__attribute__((used, aligned(4)))
ric_rings_event_transaction_t ric_rings_event_transaction_storage;
#endif
#if !RIC_RINGS_ONLY
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_processor_storage[sizeof(clouds::GranularProcessor)];

/* One contiguous 118,912-byte pool supports mutually exclusive layouts.
 * Granular/Stretch/Looping Delay: 32,768 B recording + 53,376 B FX workspace,
 * followed by a second 32,768 B recording channel.
 * Spectral: two 59,456 B phase-vocoder channel workspaces; Spectral skips the
 * unused Clouds FX/correlator workspace and internal reverb. */
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_buffer_pool[118912];
static const size_t ric_clouds_normal_large_bytes = 86144u;
static const size_t ric_clouds_normal_small_bytes = 32768u;
static const size_t ric_clouds_spectral_channel_bytes =
    sizeof ric_clouds_buffer_pool / 2u;
static_assert(ric_clouds_normal_large_bytes +
                  ric_clouds_normal_small_bytes ==
                  sizeof ric_clouds_buffer_pool,
              "normal Clouds layout must exactly cover the shared pool");
static_assert(ric_clouds_spectral_channel_bytes * 2u ==
                  sizeof ric_clouds_buffer_pool,
              "Spectral channel slices must exactly cover the shared pool");
static_assert(ric_clouds_spectral_channel_bytes >= 53056u,
              "Spectral phase-vocoder channel workspace is undersized");
#endif
}

static uint8_t ric_dsp_constructed;
static uint8_t ric_dsp_initialised;
#if !RIC_RINGS_ONLY
static uint8_t ric_clouds_prepared;
#endif

#if !RIC_RINGS_ONLY
static clouds::GranularProcessor *clouds_processor();

/* Atomic parameter mailbox. A sequence counter makes each audio-block read
 * coherent; the ISR attempts once and skips an update if the UI is writing. */
static volatile uint32_t ric_clouds_param_seq;
static volatile uint32_t ric_clouds_param_bits[10] = {
    0x3f000000u, 0x3f000000u, 0x3f000000u, 0x3f000000u,
    0x3f000000u, 0x3f000000u, 0x3f000000u, 0u, 0u, 0u
};
static ric_clouds_params_t ric_clouds_applied = {
    0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0u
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
static void ric_clouds_apply_pending(void)
{
    uint32_t before = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before & 1u)
        return;
    ric_clouds_params_t p;
    float *v = &p.position;
    for (uint32_t i = 0; i < 9u; ++i)
        v[i] = ric_bits_float(__atomic_load_n(&ric_clouds_param_bits[i], __ATOMIC_RELAXED));
    p.freeze = __atomic_load_n(&ric_clouds_param_bits[9], __ATOMIC_RELAXED);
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
    /* Rings DSP constants are fixed at 48 kHz (rings/dsp/dsp.h). The caller must
     * resample the FM-1 44.1176 kHz stream before entering this ABI. */
    if (sample_rate_hz != 48000u || ric_dsp_construct() != 0)
        return -1;
    rings_part()->Init(); /* product overlay removes the legacy reverb member and model */
    rings_strummer()->Init(static_cast<float>(inter_onset_us) * 0.000001f,
                           static_cast<float>(sample_rate_hz));
#if !RIC_RINGS_ONLY
    clouds_processor()->Init(
        ric_clouds_buffer_pool, ric_clouds_normal_large_bytes,
        ric_clouds_buffer_pool + ric_clouds_normal_large_bytes,
        ric_clouds_normal_small_bytes);
    /* The upstream constructor leaves playback mode and several runtime flags
     * untouched. Establish every field used by Process(), select the product's
     * default mode, and perform its allocator/workspace setup here, before the
     * audio interrupt can call the processor. */
    clouds::Parameters *clouds_params = clouds_processor()->mutable_parameters();
    clouds_params->position = ric_clouds_applied.position;
    clouds_params->size = ric_clouds_applied.size;
    clouds_params->pitch = ric_clouds_applied.pitch;
    clouds_params->density = ric_clouds_applied.density;
    clouds_params->texture = ric_clouds_applied.texture;
    clouds_params->dry_wet = ric_clouds_applied.dry_wet;
    clouds_params->stereo_spread = ric_clouds_applied.stereo_spread;
    clouds_params->feedback = ric_clouds_applied.feedback;
    clouds_params->reverb = ric_clouds_applied.reverb;
    clouds_params->freeze = ric_clouds_applied.freeze != 0u;
    clouds_params->trigger = false;
    clouds_params->gate = false;
    clouds_processor()->set_silence(false);
    clouds_processor()->set_bypass(false);
    clouds_processor()->set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
    clouds_processor()->Prepare();
    ric_clouds_prepared = 1u;
#endif
    ric_dsp_initialised = 1;
    return 0;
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

extern "C" int32_t ric_rings_process_events(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_strum_event_t *events, uint32_t event_count)
{
    if (!ric_dsp_initialised || !ric_rings_valid_performance(performance_state) ||
        !ric_rings_valid_patch(patch) || !input || !out || !aux ||
        frames > rings::kMaxBlockSize || event_count > 2u ||
        (event_count && !events))
        return -1;
    rings::StrumEvent native_events[2] = {};
    for (uint32_t i = 0; i < event_count; ++i) {
        if (events[i].reserved || !events[i].source_mask ||
            (events[i].source_mask & ~3u) || events[i].sample_offset >= frames ||
            (i && events[i].sample_offset < events[i - 1u].sample_offset))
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

extern "C" int32_t ric_rings_process_timeline(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_pitch_event_t *pitch_events, uint32_t pitch_event_count,
    const ric_rings_strum_event_t *strum_events, uint32_t strum_event_count)
{
    if (!ric_dsp_initialised ||
        !ric_rings_valid_performance(performance_state) ||
        !ric_rings_valid_patch(patch) || !input || !out || !aux ||
        !frames || frames > rings::kMaxBlockSize ||
        (!pitch_event_count && !strum_event_count) ||
        pitch_event_count > rings::kMaxBlockSize || strum_event_count > 2u ||
        (pitch_event_count && !pitch_events) ||
        (strum_event_count && !strum_events))
        return -1;

    rings::PitchEvent native_pitch_events[rings::kMaxBlockSize] = {};
    for (uint32_t i = 0; i < pitch_event_count; ++i) {
        if (pitch_events[i].reserved ||
            pitch_events[i].sample_offset >= frames ||
            (i && pitch_events[i].sample_offset <=
                      pitch_events[i - 1u].sample_offset) ||
            !(pitch_events[i].note >= 0.0f &&
              pitch_events[i].note <= 127.0f))
            return -1;
        native_pitch_events[i].sample_offset = pitch_events[i].sample_offset;
        native_pitch_events[i].note = pitch_events[i].note;
    }

    rings::StrumEvent native_strum_events[2] = {};
    for (uint32_t i = 0; i < strum_event_count; ++i) {
        if (strum_events[i].reserved || !strum_events[i].source_mask ||
            (strum_events[i].source_mask & ~3u) ||
            strum_events[i].sample_offset >= frames ||
            (i && strum_events[i].sample_offset <
                      strum_events[i - 1u].sample_offset))
            return -1;
        native_strum_events[i].sample_offset = strum_events[i].sample_offset;
        native_strum_events[i].source_mask = strum_events[i].source_mask;
    }

    const rings::PerformanceState state =
        ric_rings_to_cpp(*performance_state);
    const rings::Patch product_patch = ric_rings_to_cpp(*patch);
    return rings_part()->ProcessWithPitchAndStrumEvents(
        state, product_patch, input, out, aux, frames,
        pitch_event_count ? native_pitch_events : NULL, pitch_event_count,
        strum_event_count ? native_strum_events : NULL, strum_event_count)
        ? 0 : -1;
}

extern "C" int32_t ric_rings_process_pitch_events(
    const ric_rings_performance_t *performance_state,
    const ric_rings_patch_t *patch,
    const float *input, float *out, float *aux, uint32_t frames,
    const ric_rings_pitch_event_t *events, uint32_t event_count)
{
    return ric_rings_process_timeline(
        performance_state, patch, input, out, aux, frames,
        events, event_count, NULL, 0u);
}

extern "C" int32_t ric_rings_process(const ric_rings_performance_t *performance_state,
                                      const ric_rings_patch_t *patch,
                                      const float *input, float *out, float *aux, uint32_t frames)
{
    return ric_rings_process_events(performance_state, patch, input, out, aux,
                                    frames, NULL, 0u);
}

#if !RIC_RINGS_ONLY
extern "C" int32_t ric_clouds_set_mode(uint32_t mode)
{
    if (!ric_dsp_initialised || mode >= clouds::PLAYBACK_MODE_LAST)
        return -1;
    if (mode == clouds::PLAYBACK_MODE_SPECTRAL) {
        clouds_processor()->SetBufferLayout(
            ric_clouds_buffer_pool, ric_clouds_spectral_channel_bytes,
            ric_clouds_buffer_pool + ric_clouds_spectral_channel_bytes,
            ric_clouds_spectral_channel_bytes);
    } else {
        clouds_processor()->SetBufferLayout(
            ric_clouds_buffer_pool, ric_clouds_normal_large_bytes,
            ric_clouds_buffer_pool + ric_clouds_normal_large_bytes,
            ric_clouds_normal_small_bytes);
    }
    clouds_processor()->set_playback_mode(static_cast<clouds::PlaybackMode>(mode));
    ric_clouds_prepared = 0u;
    return 0;
}

extern "C" int32_t ric_clouds_prepare(void)
{
    if (!ric_dsp_initialised)
        return -1;
    clouds_processor()->Prepare();
    ric_clouds_prepared = 1u;
    return 0;
}

extern "C" void ric_clouds_process(int16_t *input_interleaved,
                                    int16_t *output_interleaved, uint32_t frames)
{
    if (!ric_dsp_initialised || !ric_clouds_prepared ||
        !input_interleaved || !output_interleaved ||
        frames > clouds::kMaxBlockSize)
        return;
    ric_clouds_apply_pending();
    clouds_processor()->Process(
        reinterpret_cast<clouds::ShortFrame *>(input_interleaved),
        reinterpret_cast<clouds::ShortFrame *>(output_interleaved), frames);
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
    uint32_t seq = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_RELAXED);
    if (seq & 1u)
        ++seq;
    __atomic_store_n(&ric_clouds_param_seq, seq + 1u, __ATOMIC_RELEASE);
    for (uint32_t i = 0; i < 9u; ++i)
        __atomic_store_n(&ric_clouds_param_bits[i], ric_float_bits(values[i]), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[9], params->freeze ? 1u : 0u, __ATOMIC_RELAXED);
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
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    return before == after && !(after & 1u) ? 0 : -1;
}

#endif

extern "C" uint32_t ric_dsp_abi_version(void)
{
    return 0x00010000u;
}

extern "C" void ric_dsp_get_sizes(ric_dsp_sizes_t *sizes)
{
    if (!sizes)
        return;
    sizes->rings_part_bytes = sizeof(rings::Part);
    sizes->rings_strummer_bytes = sizeof(rings::Strummer);
#if RIC_RINGS_ONLY
    sizes->clouds_processor_bytes = 0u;
    sizes->clouds_large_buffer_bytes = 0u;
    sizes->clouds_small_buffer_bytes = 0u;
#else
    sizes->clouds_processor_bytes = sizeof(clouds::GranularProcessor);
    sizes->clouds_large_buffer_bytes = ric_clouds_normal_large_bytes;
    sizes->clouds_small_buffer_bytes = ric_clouds_normal_small_bytes;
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
#if !RIC_RINGS_ONLY
        reinterpret_cast<ric_root_fn>(&ric_clouds_set_mode),
        reinterpret_cast<ric_root_fn>(&ric_clouds_prepare),
        reinterpret_cast<ric_root_fn>(&ric_clouds_process),
        reinterpret_cast<ric_root_fn>(&ric_clouds_set_params),
        reinterpret_cast<ric_root_fn>(&ric_clouds_get_params),
#endif
        reinterpret_cast<ric_root_fn>(&ric_dsp_get_sizes)
    };

extern "C" uint32_t ric_dsp_link_anchor(void)
{
    uintptr_t roots = reinterpret_cast<uintptr_t>(&ric_dsp_code_roots[0]);
    uintptr_t part = reinterpret_cast<uintptr_t>(ric_rings_part_storage);
    uintptr_t strummer = reinterpret_cast<uintptr_t>(ric_rings_strummer_storage);
#if RIC_RINGS_ONLY
    uintptr_t transaction = reinterpret_cast<uintptr_t>(&ric_rings_event_transaction_storage);
    return static_cast<uint32_t>(roots ^ part ^ strummer ^ transaction ^
        sizeof(rings::Part) ^ sizeof(rings::Strummer) ^
        sizeof(ric_rings_event_transaction_storage));
#else
    uintptr_t processor = reinterpret_cast<uintptr_t>(ric_clouds_processor_storage);
    uintptr_t large = reinterpret_cast<uintptr_t>(ric_clouds_buffer_pool);
    uintptr_t small = reinterpret_cast<uintptr_t>(
        ric_clouds_buffer_pool + ric_clouds_normal_large_bytes);
    return static_cast<uint32_t>(roots ^ part ^ strummer ^ processor ^ large ^ small ^
        sizeof(rings::Part) ^ sizeof(rings::Strummer) ^ sizeof(clouds::GranularProcessor));
#endif
}
