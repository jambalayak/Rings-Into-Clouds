#include <assert.h>
#include <stdint.h>
#include "../firmware/src/rings_external_seq_offset.h"
#include "../firmware/src/rings_external_seq_segment.h"

int main(void)
{
    uint32_t at = 99u;

    /* Segment origin and overdue threshold are both due immediately. */
    assert(ric_external_seq_threshold_offset(100u, 100u, 100u,
        12u, 20u, 64u, &at));
    assert(at == 12u);
    assert(ric_external_seq_threshold_offset(100u, 100u, 99u,
        12u, 20u, 64u, &at));
    assert(at == 12u);

    /* Interior crossings use the first sample at/after the phase crossing. */
    assert(ric_external_seq_threshold_offset(100u, 100u, 125u,
        12u, 20u, 64u, &at));
    assert(at == 17u); /* ceil(25 * 20 / 100) */
    assert(ric_external_seq_threshold_offset(100u, 100u, 126u,
        12u, 20u, 64u, &at));
    assert(at == 18u); /* ceil(26 * 20 / 100) */

    /* The phase end is exclusive; the next segment owns that threshold. */
    at = 77u;
    assert(!ric_external_seq_threshold_offset(100u, 100u, 200u,
        12u, 20u, 64u, &at));
    assert(at == 77u);

    /* Zero phase advance cannot reach a future threshold. */
    assert(!ric_external_seq_threshold_offset(100u, 0u, 101u,
        12u, 20u, 64u, &at));
    assert(at == 77u);

    /* Zero-sample segments can only dispatch already-due work at origin. */
    assert(ric_external_seq_threshold_offset(100u, 100u, 100u,
        12u, 0u, 64u, &at));
    assert(at == 12u);
    assert(!ric_external_seq_threshold_offset(100u, 100u, 101u,
        12u, 0u, 64u, &at));

    /* Adjacent segments preserve absolute sample positions. A threshold at
     * the first segment's exclusive phase end belongs to segment two. */
    assert(!ric_external_seq_threshold_offset(200u, 40u, 240u,
        8u, 10u, 64u, &at));
    assert(ric_external_seq_threshold_offset(240u, 60u, 240u,
        18u, 15u, 64u, &at));
    assert(at == 18u);
    assert(ric_external_seq_threshold_offset(240u, 60u, 270u,
        18u, 15u, 64u, &at));
    assert(at == 26u); /* ceil(30 * 15 / 60), plus segment origin */

    /* A threshold exactly at a segment boundary maps to the next segment's
     * origin, not the previous segment's final sample. */
    assert(!ric_external_seq_threshold_offset(0u, 32u, 32u,
        0u, 16u, 64u, &at));
    assert(ric_external_seq_threshold_offset(32u, 32u, 32u,
        16u, 16u, 64u, &at));
    assert(at == 16u);

    /* Invalid origins, spans, block sizes and phase overflow fail closed. */
    assert(!ric_external_seq_threshold_offset(0u, 1u, 0u,
        64u, 0u, 64u, &at));
    assert(!ric_external_seq_threshold_offset(0u, 1u, 0u,
        12u, 53u, 64u, &at));
    assert(!ric_external_seq_threshold_offset(0u, 1u, 0u,
        0u, 0u, 0u, &at));
    assert(!ric_external_seq_threshold_offset(UINT32_MAX - 2u, 8u, UINT32_MAX,
        0u, 8u, 64u, &at));
    assert(!ric_external_seq_threshold_offset(100u, 100u, 201u,
        12u, 20u, 64u, &at));
    /* Exhaustively compare inverse mapping with integer-ceiling arithmetic. */
    {
        uint32_t phase, samples, threshold;
        for (phase = 1u; phase <= 32u; ++phase) {
            for (samples = 0u; samples <= 32u; ++samples) {
                for (threshold = 99u; threshold <= 133u; ++threshold) {
                    uint32_t expected = 0u, mapped = 0xA5A5u;
                    int due;
                    if (threshold <= 100u) {
                        due = 1;
                    } else if (threshold < 100u + phase && samples) {
                        uint32_t relative = threshold - 100u;
                        expected = (relative * samples + phase - 1u) / phase;
                        due = expected < samples;
                    } else {
                        due = 0;
                    }
                    if (due) {
                        assert(ric_external_seq_threshold_offset(100u, phase,
                            threshold, 3u, samples, 64u, &mapped));
                        assert(mapped == 3u + expected);
                    } else {
                        assert(!ric_external_seq_threshold_offset(100u, phase,
                            threshold, 3u, samples, 64u, &mapped));
                        assert(mapped == 0xA5A5u);
                    }
                }
            }
        }
    }
    /* Invert the production external-grid mapping at every sample in a
     * segment. The returned phase is the greatest integer threshold already
     * due at that sample; the next phase unit must be later or exclusive. */
    {
        ric_rings_external_seq_segment_t segment = {
            0u, 100u, 24000u, 0u, 12u, 32u, 64u, 0u
        };
        uint32_t sample;
        for (sample = 12u; sample < 32u; ++sample) {
            uint32_t phase_at, mapped, next;
            assert(ric_rings_external_seq_phase_at_sample(&segment,
                100u, 100u, sample, &phase_at));
            assert(phase_at >= 100u && phase_at <= 200u);
            if (phase_at > 100u) {
                assert(ric_rings_external_seq_event_offset(&segment,
                    100u, phase_at, &mapped));
                assert(mapped <= sample);
            }
            if (phase_at < 200u &&
                ric_rings_external_seq_event_offset(&segment, 100u,
                    phase_at + 1u, &next))
                assert(next > sample);
        }
        sample = 32u;
        assert(!ric_rings_external_seq_phase_at_sample(&segment,
            100u, 100u, sample, &at)); /* exclusive segment end */
        segment.include_segment_end = 1u;
        assert(ric_rings_external_seq_phase_at_sample(&segment,
            100u, 100u, sample, &at));
        assert(at == 200u);
    }
    return 0;
}
