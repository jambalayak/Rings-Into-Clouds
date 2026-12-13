#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "firmware/src/rings_stream_bridge.h"

struct Probe {
    uint32_t strummer_calls = 0;
    uint32_t part_calls = 0;
    uint32_t part_calls_at_strummer = 0;
    uint32_t part_frames = 0;
    uint32_t event_calls = 0;
    uint8_t masks[32] = {};
    uint64_t event_positions[32] = {};
    uint32_t mask_count = 0;
    float first_input = 0.0f;
    float last_input = 0.0f;
};
static Probe probe;

static int32_t mock_strummer(const float *exciter, uint32_t frames,
                             ric_rings_performance_t *performance)
{
    assert(exciter && frames && frames <= RIC_RATE_MAX_OUTPUT_BLOCK);
    ++probe.strummer_calls;
    probe.part_calls_at_strummer = probe.part_calls;
    performance->strum = 1u; /* one block-level external Strummer result */
    return 0;
}
static int32_t mock_part(const ric_rings_performance_t *performance,
                         const ric_rings_patch_t *, const float *input,
                         float *out, float *aux, uint32_t frames,
                         const ric_rings_strum_event_t *events,
                         uint32_t event_count)
{
    assert(input && out && aux && frames && frames <= 24u);
    ++probe.part_calls;
    assert(performance->strum ==
           (probe.part_calls == probe.part_calls_at_strummer + 1u ? 1u : 0u));
    probe.part_frames += frames;
    if (probe.part_calls == 1u) probe.first_input = input[0];
    probe.last_input = input[frames - 1u];
    if (event_count) {
        assert(events && event_count == 1u && events[0].sample_offset == 0u);
        assert(probe.mask_count < 32u);
        probe.masks[probe.mask_count] = events[0].source_mask;
        probe.event_positions[probe.mask_count] = probe.part_frames - frames;
        ++probe.mask_count;
        ++probe.event_calls;
    }
    for (uint32_t i = 0; i < frames; ++i) {
        out[i] = input[i] * 2.0f;
        aux[i] = input[i] * 3.0f;
    }
    return 0;
}

int main()
{
    ric_rings_stream_t stream;
    ric_rings_stream_ops_t ops = {mock_strummer, mock_part};
    ric_rings_performance_t performance = {};
    ric_rings_patch_t patch = {0.5f, 0.5f, 0.5f, 0.5f};
    float input[32], out[RIC_RINGS_STREAM_MAX_OUTPUT], aux[RIC_RINGS_STREAM_MAX_OUTPUT];
    ric_rings_stream_event_t events[3] = {{10u, MARBLES_TRIGGER_MASK_T1},
                                          {10u, MARBLES_TRIGGER_MASK_T2},
                                          {31u, MARBLES_TRIGGER_MASK_T1}};
    ric_rings_stream_init(&stream);
    for (uint32_t i = 0; i < 32u; ++i) input[i] = 0.25f + (float)i / 128.0f;

    int32_t count = ric_rings_stream_process(&stream, &ops, &performance, &patch,
        input, 32u, events, 3u, out, aux, RIC_RINGS_STREAM_MAX_OUTPUT);
    assert(count == 32);
    assert(probe.strummer_calls == 1u);
    assert(probe.part_calls >= 2u && probe.part_frames > 32u);
    assert(probe.event_calls == 1u);
    assert(probe.masks[0] == (MARBLES_TRIGGER_MASK_T1 | MARBLES_TRIGGER_MASK_T2));
    assert(probe.event_positions[0] == ric_rate_event_frame(10u, 0u));
    for (int32_t i = 0; i < count; ++i) {
        assert(std::isfinite(out[i]) && std::isfinite(aux[i]));
        assert(std::fabs(aux[i] - out[i] * 1.5f) < 1.0e-5f);
    }

    /* A second fragmented block proves converter/scheduler state carries on. */
    count = ric_rings_stream_process(&stream, &ops, &performance, &patch,
        input, 32u, nullptr, 0u, out, aux, RIC_RINGS_STREAM_MAX_OUTPUT);
    assert(count == 32);
    assert(probe.strummer_calls == 2u);
    assert(probe.event_calls == 2u);
    assert(probe.masks[1] == MARBLES_TRIGGER_MASK_T1);
    assert(probe.event_positions[1] == ric_rate_event_frame(31u, 0u));
    assert(stream.input_frames == 64u);
    assert(stream.rings_frames == stream.events.cursor);
    assert(stream.to_fm.phase + stream.to_rings.phase == RIC_RATE_DOWN_M - 1u);
    assert(probe.part_frames == stream.rings_frames);

    /* The complementary converter phase must preserve exact frame counts
     * over a long run of ordinary 32-sample FM-1 blocks. */
    uint32_t total_returned = (uint32_t)count + 32u;
    for (uint32_t block = 0; block < 100u; ++block) {
        count = ric_rings_stream_process(&stream, &ops, &performance, &patch,
            input, 32u, nullptr, 0u, out, aux, RIC_RINGS_STREAM_MAX_OUTPUT);
        assert(count == 32);
        assert(stream.to_fm.phase + stream.to_rings.phase == RIC_RATE_DOWN_M - 1u);
        total_returned += (uint32_t)count;
    }
    assert(total_returned == 102u * 32u);

    /* Invalid event batches are rejected before the Strummer or DSP is called. */
    ric_rings_stream_event_t invalid = {32u, MARBLES_TRIGGER_MASK_T1};
    const uint32_t before = probe.strummer_calls;
    assert(ric_rings_stream_process(&stream, &ops, &performance, &patch,
        input, 32u, &invalid, 1u, out, aux, RIC_RINGS_STREAM_MAX_OUTPUT) == -1);
    assert(probe.strummer_calls == before);

    const uint64_t frames_before_capacity_failure = stream.input_frames;
    const uint32_t converter_frames_before_capacity_failure = stream.to_rings.input_frames;
    assert(ric_rings_stream_process(&stream, &ops, &performance, &patch,
        input, 32u, nullptr, 0u, out, aux, 0u) == -1);
    assert(stream.input_frames == frames_before_capacity_failure);
    assert(stream.to_rings.input_frames == converter_frames_before_capacity_failure);
    assert(probe.strummer_calls == before);

    std::puts("Rings streaming bridge: stateful 44.1/48 kHz conversion, one Strummer call per block, <=24-frame Part chunks, T1/T2 coalescing, independent OUT/AUX and invalid-event rejection passed.");
}
