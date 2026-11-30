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
#include "rings/dsp/part.h"
#include "rings/dsp/strummer.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "clouds/dsp/granular_processor.h"
#include "clouds/dsp/frame.h"

extern "C" {
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_rings_part_storage[sizeof(rings::Part)];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_rings_strummer_storage[sizeof(rings::Strummer)];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_processor_storage[sizeof(clouds::GranularProcessor)];

/* Mode-specific Clouds workspace sharing. Normal modes use 32,768 bytes per
 * recording channel plus 43,008 B of shared diffuser/reverb/WSOLA workspace
 * in the large buffer (42,520 B is allocated by upstream; the remainder is
 * alignment/headroom). Spectral uses 65,344 B per channel: 16,384 B FFT
 * scratch + 24,576 B STFT analysis/synthesis + 24,384 B for two magnitude
 * textures and phase arrays. The phase vocoder does not use normal effects/
 * WSOLA workspace, so the large-buffer tail is reused for spectral scratch.
 * The upstream overlay enforces this split. */
#define RIC_CLOUDS_NORMAL_CHANNEL_BYTES 32768u
#define RIC_CLOUDS_SPECTRAL_CHANNEL_BYTES 65344u
#define RIC_CLOUDS_NORMAL_WORKSPACE_BYTES 43008u
#define RIC_CLOUDS_LARGE_BUFFER_BYTES \
    (RIC_CLOUDS_NORMAL_CHANNEL_BYTES + RIC_CLOUDS_NORMAL_WORKSPACE_BYTES)
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_large_buffer[RIC_CLOUDS_LARGE_BUFFER_BYTES];
__attribute__((used, section(".pool"), aligned(16)))
unsigned char ric_clouds_small_buffer[RIC_CLOUDS_SPECTRAL_CHANNEL_BYTES];
}

static uint8_t ric_dsp_constructed;
static volatile uint32_t ric_rings_param_seq;
static volatile uint32_t ric_rings_param_bits[7] = {
    0x3f000000u, 0x3f000000u, 0x3f000000u, 0x3f000000u, 0u, 4u, 0u
};
static uint32_t ric_rings_applied_seq;
static rings::Patch ric_rings_applied_patch = {0.5f, 0.5f, 0.5f, 0.5f};

static clouds::GranularProcessor *clouds_processor();

/* Atomic parameter mailbox. A sequence counter makes each audio-block read
 * coherent; the ISR attempts once and skips an update if the UI is writing. */
static volatile uint32_t ric_clouds_param_seq;
static volatile uint32_t ric_clouds_param_bits[12];
/* mode and bypass share the sequence counter with continuous controls, so one
 * audio block observes one complete project-state snapshot. Quality is fixed. */
static ric_clouds_options_t ric_clouds_applied_options = {
    RIC_CLOUDS_MODE_GRANULAR, 0u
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
    ric_clouds_options_t options;
    options.mode = __atomic_load_n(&ric_clouds_param_bits[10], __ATOMIC_RELAXED);
    options.bypass = __atomic_load_n(&ric_clouds_param_bits[11], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || !ric_clouds_options_valid(&options))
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
    clouds_processor()->set_playback_mode(static_cast<clouds::PlaybackMode>(options.mode));
    clouds_processor()->set_bypass(options.bypass != 0u);
    /* Fixed product profile: stock full-quality stereo, 16-bit recording. */
    clouds_processor()->set_quality(0);
    ric_clouds_applied = p;
    ric_clouds_applied_options = options;
}

static rings::Part *rings_part()
{
    return reinterpret_cast<rings::Part *>(ric_rings_part_storage);
}

static rings::Strummer *rings_strummer()
{
    return reinterpret_cast<rings::Strummer *>(ric_rings_strummer_storage);
}

static clouds::GranularProcessor *clouds_processor()
{
    return reinterpret_cast<clouds::GranularProcessor *>(ric_clouds_processor_storage);
}

static void ric_rings_apply_pending(void)
{
    uint32_t before = __atomic_load_n(&ric_rings_param_seq, __ATOMIC_ACQUIRE);
    if (before == ric_rings_applied_seq || (before & 1u))
        return;
    uint32_t bits[7];
    for (uint32_t i = 0; i < 7u; ++i)
        bits[i] = __atomic_load_n(&ric_rings_param_bits[i], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_rings_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u))
        return;
    rings::Part *part = rings_part();
    part->set_model(static_cast<rings::ResonatorModel>(bits[4]));
    part->set_polyphony(static_cast<int32_t>(bits[5]));
    part->set_bypass(bits[6] != 0u);
    ric_rings_applied_patch.structure = ric_bits_float(bits[0]);
    ric_rings_applied_patch.brightness = ric_bits_float(bits[1]);
    ric_rings_applied_patch.damping = ric_bits_float(bits[2]);
    ric_rings_applied_patch.position = ric_bits_float(bits[3]);
    ric_rings_applied_seq = after;
}

extern "C" int32_t ric_rings_set_project_state(const ric_rings_project_state_t *state)
{
    if (!ric_rings_project_valid(state))
        return -1;
    uint32_t seq = __atomic_load_n(&ric_rings_param_seq, __ATOMIC_RELAXED);
    if (seq & 1u) ++seq;
    __atomic_store_n(&ric_rings_param_seq, seq + 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&ric_rings_param_bits[0], ric_float_bits(state->structure), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_bits[1], ric_float_bits(state->brightness), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_bits[2], ric_float_bits(state->damping), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_bits[3], ric_float_bits(state->position), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_bits[4], state->model, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_bits[5], state->polyphony, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_bits[6], state->bypass, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_rings_param_seq, seq + 2u, __ATOMIC_RELEASE);
    return 0;
}

extern "C" int32_t ric_rings_get_project_state(ric_rings_project_state_t *state)
{
    if (!state) return -1;
    uint32_t before = __atomic_load_n(&ric_rings_param_seq, __ATOMIC_ACQUIRE);
    if (before & 1u) return -1;
    ric_rings_project_state_t staged;
    staged.structure = ric_bits_float(__atomic_load_n(&ric_rings_param_bits[0], __ATOMIC_RELAXED));
    staged.brightness = ric_bits_float(__atomic_load_n(&ric_rings_param_bits[1], __ATOMIC_RELAXED));
    staged.damping = ric_bits_float(__atomic_load_n(&ric_rings_param_bits[2], __ATOMIC_RELAXED));
    staged.position = ric_bits_float(__atomic_load_n(&ric_rings_param_bits[3], __ATOMIC_RELAXED));
    staged.model = static_cast<uint8_t>(__atomic_load_n(&ric_rings_param_bits[4], __ATOMIC_RELAXED));
    staged.polyphony = static_cast<uint8_t>(__atomic_load_n(&ric_rings_param_bits[5], __ATOMIC_RELAXED));
    staged.bypass = static_cast<uint8_t>(__atomic_load_n(&ric_rings_param_bits[6], __ATOMIC_RELAXED));
    uint32_t after = __atomic_load_n(&ric_rings_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || !ric_rings_project_valid(&staged)) return -1;
    *state = staged;
    return 0;
}

extern "C" int32_t ric_dsp_construct(void)
{
    if (!ric_dsp_constructed) {
        new (ric_rings_part_storage) rings::Part();
        new (ric_rings_strummer_storage) rings::Strummer();
        new (ric_clouds_processor_storage) clouds::GranularProcessor();
        ric_dsp_constructed = 1;
    }
    return 0;
}

extern "C" int32_t ric_dsp_init(uint32_t sample_rate_hz, uint32_t inter_onset_us)
{
    if (ric_dsp_construct() != 0 || !sample_rate_hz)
        return -1;
    rings_part()->Init(); /* five-model FM-1 source overlay; no Rings reverb allocation */
    rings_strummer()->Init(static_cast<float>(inter_onset_us) * 0.000001f,
                           static_cast<float>(sample_rate_hz));
    clouds_processor()->Init(ric_clouds_large_buffer, sizeof ric_clouds_large_buffer,
                             ric_clouds_small_buffer, sizeof ric_clouds_small_buffer);
    return 0;
}

extern "C" void ric_rings_strummer_process(const float *exciter, uint32_t frames,
                                             void *performance_state)
{
    if (!ric_dsp_constructed || !performance_state || frames > rings::kMaxBlockSize)
        return;
    rings_strummer()->Process(exciter, frames,
        static_cast<rings::PerformanceState *>(performance_state));
}

extern "C" void ric_rings_process(const void *performance_state, const void *patch,
                                  const float *input, float *out, float *aux, uint32_t frames)
{
    if (!ric_dsp_constructed || !performance_state ||
        !out || !aux || frames > rings::kMaxBlockSize)
        return;
    ric_rings_apply_pending();
    const rings::Patch *active_patch = patch
        ? static_cast<const rings::Patch *>(patch)
        : &ric_rings_applied_patch;
    rings_part()->Process(*static_cast<const rings::PerformanceState *>(performance_state),
                          *active_patch, input, out, aux, frames);
}

extern "C" void ric_clouds_prepare(void)
{
    if (ric_dsp_constructed) {
        /* Parameter and mode changes may rebuild substantial Clouds state.
         * Apply them and prepare here, from the main loop with audio stopped
         * or otherwise excluded; never do this work in the audio interrupt. */
        ric_clouds_apply_pending();
        clouds_processor()->Prepare();
    }
}

extern "C" void ric_clouds_process(int16_t *input_interleaved,
                                    int16_t *output_interleaved, uint32_t frames)
{
    if (!ric_dsp_constructed || !input_interleaved || !output_interleaved ||
        frames > clouds::kMaxBlockSize)
        return;
    /* The caller must have applied pending controls and called
     * ric_clouds_prepare() outside the audio interrupt before this bounded block. */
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
        if (!ric_float32_project_range(values[i]))
            return -1;
    if (params->freeze > 1u)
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
    ric_clouds_params_t staged;
    float *v = &staged.position;
    for (uint32_t i = 0; i < 9u; ++i)
        v[i] = ric_bits_float(__atomic_load_n(&ric_clouds_param_bits[i], __ATOMIC_RELAXED));
    staged.freeze = __atomic_load_n(&ric_clouds_param_bits[9], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || staged.freeze > 1u)
        return -1;
    *params = staged;
    return 0;
}


extern "C" int32_t ric_clouds_set_options(const ric_clouds_options_t *options)
{
    if (!ric_clouds_options_valid(options))
        return -1;
    uint32_t seq = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_RELAXED);
    if (seq & 1u)
        ++seq;
    __atomic_store_n(&ric_clouds_param_seq, seq + 1u, __ATOMIC_RELEASE);
    __atomic_store_n(&ric_clouds_param_bits[10], options->mode, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[11], options->bypass, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_seq, seq + 2u, __ATOMIC_RELEASE);
    return 0;
}

extern "C" int32_t ric_clouds_get_options(ric_clouds_options_t *options)
{
    if (!options)
        return -1;
    uint32_t before = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before & 1u)
        return -1;
    ric_clouds_options_t staged;
    staged.mode = __atomic_load_n(&ric_clouds_param_bits[10], __ATOMIC_RELAXED);
    staged.bypass = __atomic_load_n(&ric_clouds_param_bits[11], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || !ric_clouds_options_valid(&staged))
        return -1;
    *options = staged;
    return 0;
}

extern "C" int32_t ric_clouds_set_state(const ric_clouds_state_t *state)
{
    if (!state || !ric_clouds_options_valid(&state->options))
        return -1;
    const float values[] = {state->params.position, state->params.size, state->params.pitch,
        state->params.density, state->params.texture, state->params.dry_wet,
        state->params.stereo_spread, state->params.feedback, state->params.reverb};
    for (uint32_t i = 0; i < 9u; ++i)
        if (!ric_float32_project_range(values[i]))
            return -1;
    if (state->params.freeze > 1u)
        return -1;
    uint32_t seq = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_RELAXED);
    if (seq & 1u)
        ++seq;
    __atomic_store_n(&ric_clouds_param_seq, seq + 1u, __ATOMIC_RELEASE);
    for (uint32_t i = 0; i < 9u; ++i)
        __atomic_store_n(&ric_clouds_param_bits[i], ric_float_bits(values[i]), __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[9], state->params.freeze ? 1u : 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[10], state->options.mode, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_bits[11], state->options.bypass, __ATOMIC_RELAXED);
    __atomic_store_n(&ric_clouds_param_seq, seq + 2u, __ATOMIC_RELEASE);
    return 0;
}

extern "C" int32_t ric_clouds_get_state(ric_clouds_state_t *state)
{
    if (!state)
        return -1;
    uint32_t before = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before & 1u)
        return -1;
    ric_clouds_state_t staged;
    float *v = &staged.params.position;
    for (uint32_t i = 0; i < 9u; ++i)
        v[i] = ric_bits_float(__atomic_load_n(&ric_clouds_param_bits[i], __ATOMIC_RELAXED));
    staged.params.freeze = __atomic_load_n(&ric_clouds_param_bits[9], __ATOMIC_RELAXED);
    staged.options.mode = __atomic_load_n(&ric_clouds_param_bits[10], __ATOMIC_RELAXED);
    staged.options.bypass = __atomic_load_n(&ric_clouds_param_bits[11], __ATOMIC_RELAXED);
    uint32_t after = __atomic_load_n(&ric_clouds_param_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || staged.params.freeze > 1u ||
        !ric_clouds_options_valid(&staged.options))
        return -1;
    for (uint32_t i = 0; i < 9u; ++i)
        if (!ric_float32_project_range(v[i]))
            return -1;
    *state = staged;
    return 0;
}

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
    sizes->clouds_processor_bytes = sizeof(clouds::GranularProcessor);
    sizes->clouds_large_buffer_bytes = sizeof ric_clouds_large_buffer;
    sizes->clouds_small_buffer_bytes = sizeof ric_clouds_small_buffer;
}

/* Keep all exported entry points live if section garbage collection is enabled
 * by a later linker change. The C boot call reads this table through the anchor. */
typedef void (*ric_root_fn)(void);
static ric_root_fn const volatile ric_dsp_code_roots[]
    __attribute__((used, section(".rodata.ric_dsp_roots"))) = {
        reinterpret_cast<ric_root_fn>(&ric_dsp_construct),
        reinterpret_cast<ric_root_fn>(&ric_dsp_init),
        reinterpret_cast<ric_root_fn>(&ric_rings_strummer_process),
        reinterpret_cast<ric_root_fn>(&ric_rings_process),
        reinterpret_cast<ric_root_fn>(&ric_rings_set_project_state),
        reinterpret_cast<ric_root_fn>(&ric_rings_get_project_state),
        reinterpret_cast<ric_root_fn>(&ric_clouds_prepare),
        reinterpret_cast<ric_root_fn>(&ric_clouds_process),
        reinterpret_cast<ric_root_fn>(&ric_clouds_set_params),
        reinterpret_cast<ric_root_fn>(&ric_clouds_get_params),
        reinterpret_cast<ric_root_fn>(&ric_clouds_set_state),
        reinterpret_cast<ric_root_fn>(&ric_clouds_get_state),
        reinterpret_cast<ric_root_fn>(&ric_dsp_get_sizes)
    };

extern "C" uint32_t ric_dsp_link_anchor(void)
{
    uintptr_t roots = reinterpret_cast<uintptr_t>(&ric_dsp_code_roots[0]);
    uintptr_t part = reinterpret_cast<uintptr_t>(ric_rings_part_storage);
    uintptr_t strummer = reinterpret_cast<uintptr_t>(ric_rings_strummer_storage);
    uintptr_t processor = reinterpret_cast<uintptr_t>(ric_clouds_processor_storage);
    uintptr_t large = reinterpret_cast<uintptr_t>(ric_clouds_large_buffer);
    uintptr_t small = reinterpret_cast<uintptr_t>(ric_clouds_small_buffer);
    return static_cast<uint32_t>(roots ^ part ^ strummer ^ processor ^ large ^ small ^
        sizeof(rings::Part) ^ sizeof(rings::Strummer) ^ sizeof(clouds::GranularProcessor));
}
