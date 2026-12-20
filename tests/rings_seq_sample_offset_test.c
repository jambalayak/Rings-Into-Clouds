#include <assert.h>
#include <stdint.h>
#include "../firmware/src/rings_seq_sample_offset.h"
#include "../firmware/src/rings_note_group_source.h"

int main(void)
{
    uint32_t at = 99u;
    /* Ordinary threshold, exact block start and exact block end. */
    assert(ric_seq_internal_threshold_offset(100u, 64u, 117u, &at));
    assert(at == 17u);
    assert(ric_seq_internal_threshold_offset(100u, 64u, 100u, &at));
    assert(at == 0u);
    assert(ric_seq_internal_threshold_offset(100u, 64u, 164u, &at));
    assert(at == 64u);

    /* A threshold outside this block must not modify the result. */
    at = 77u;
    assert(!ric_seq_internal_threshold_offset(100u, 64u, 165u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_threshold_offset(100u, 64u, 99u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_threshold_offset(100u, 64u, 117u, 0));
    assert(ric_seq_internal_threshold_offset(200u, 64u, 210u, &at));
    assert(at == 10u);

    /* Elapsed form, including a multi-threshold block. */
    assert(ric_seq_internal_elapsed_offset(500u, 620u, 530u, &at));
    assert(at == 30u);
    assert(ric_seq_internal_elapsed_offset(500u, 620u, 620u, &at));
    assert(at == 120u);
    assert(!ric_seq_internal_elapsed_offset(620u, 500u, 530u, &at));

    /* Segment offsets accumulate across step rollovers. The segment end is
     * exclusive, so a boundary exactly at the block end is deferred. */
    assert(ric_seq_internal_segment_offset(0u, 20u, 10u, 50u, 64u, &at));
    assert(at == 60u);
    assert(ric_seq_internal_segment_offset(20u, 30u, 15u, 50u, 64u, &at));
    assert(at == 50u); /* overdue after a parameter/phase change: due now */
    at = 77u;
    assert(!ric_seq_internal_segment_offset(0u, 64u, 64u, 0u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_segment_offset(0u, 65u, 64u, 0u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_segment_offset(0u, 10u, 5u, 64u, 64u, &at));
    assert(at == 77u);
    assert(!ric_seq_internal_segment_offset(20u, 10u, 15u, 0u, 64u, &at));
    assert(at == 77u);

    /* NUDGE/TIME is clamped to the step end, but can fire on the boundary
     * sample if the audio block continues beyond that boundary. */
    assert(ric_seq_internal_due_offset(10u, 40u, 25u, 30u, 0u, 64u, &at));
    assert(at == 15u);
    assert(ric_seq_internal_due_offset(10u, 40u, 50u, 30u, 0u, 64u, &at));
    assert(at == 20u); /* threshold past step end: fire at boundary */
    assert(ric_seq_internal_due_offset(10u, 40u, 5u, 30u, 0u, 64u, &at));
    assert(at == 0u);  /* overdue threshold: fire at segment start */
    at = 77u;
    assert(!ric_seq_internal_due_offset(0u, 64u, 80u, 64u, 0u, 64u, &at));
    assert(at == 77u); /* exact audio-block end is deferred */
    assert(ric_seq_internal_due_offset(10u, 40u, 25u, 30u, 40u, 64u, &at));
    assert(at == 55u); /* cumulative offset after an earlier step */


    /* A NUDGE/TIME due exactly at the step boundary is processed before
     * the boundary transition, provided that sample is still in this block. */
    assert(ric_seq_internal_due_offset(10u, 40u, 99u, 40u, 0u, 64u, &at));
    assert(at == 30u);
    at = 77u;
    assert(!ric_seq_internal_due_offset(10u, 40u, 99u, 40u, 34u, 64u, &at));
    assert(at == 77u); /* the same boundary is exactly at block end */

    /* Gate expiry is sample-positioned; exact block-end expiry is deferred. */
    {
        uint32_t remaining = 99u;
        assert(ric_seq_internal_gate_release_offset(17u, 64u, &at, &remaining));
        assert(at == 17u && remaining == 0u);
        assert(!ric_seq_internal_gate_release_offset(64u, 64u, &at, &remaining));
        assert(remaining == 0u);
        assert(ric_seq_internal_gate_release_offset(0u, 64u, &at, &remaining));
        assert(at == 0u && remaining == 0u);
        assert(!ric_seq_internal_gate_release_offset(100u, 64u, &at, &remaining));
        assert(remaining == 36u);
        assert(!ric_seq_internal_gate_release_offset(10u, 0u, &at, &remaining));
    }


    /* A note started mid-block consumes only the samples after its onset.
     * Its gate may therefore expire later in that same block. */
    {
        uint32_t remaining = 99u;
        assert(ric_seq_internal_gate_after_onset(20u, 17u, 64u, &at, &remaining));
        assert(at == 37u && remaining == 0u);
        /* Zero-length gate releases at the note-on sample. */
        assert(ric_seq_internal_gate_after_onset(20u, 0u, 64u, &at, &remaining));
        assert(at == 20u && remaining == 0u);
        /* Expiry exactly at block end is next block's offset zero. */
        assert(!ric_seq_internal_gate_after_onset(20u, 44u, 64u, &at, &remaining));
        assert(remaining == 0u);
        /* Expiry beyond the block carries its real-sample remainder. */
        assert(!ric_seq_internal_gate_after_onset(20u, 60u, 64u, &at, &remaining));
        assert(remaining == 16u);
        assert(!ric_seq_internal_gate_after_onset(64u, 1u, 64u, &at, &remaining));
        assert(!ric_seq_internal_gate_after_onset(20u, UINT32_MAX, 64u, &at, &remaining));
        assert(!ric_seq_internal_gate_after_onset(20u, 1u, 0u, &at, &remaining));
    }

    /* The internal-clock event offset survives the final sequencer-to-Rings
     * adapter unchanged, rather than being reset to block offset zero. */
    {
        ric_rings_note_group_t groups[3];
        uint8_t group_count = 0u;
        const uint8_t old_chord[] = {60u, 64u};
        const uint8_t next_chord[] = {62u, 65u};
        assert(ric_seq_internal_due_offset(10u, 40u, 25u, 30u,
                                           8u, 64u, &at));
        assert(at == 23u);
        assert(ric_rings_seq_build_step_transition(groups, &group_count,
            64u, at, 1u, 96u, old_chord, 2u, next_chord, 2u, 0u, 0u));
        assert(group_count == 2u);
        assert(groups[0].kind == RIC_RINGS_NOTE_OFF);
        assert(groups[1].kind == RIC_RINGS_NOTE_ON);
        assert(groups[0].sample_offset == 23u);
        assert(groups[1].sample_offset == 23u);
    }

    /* Unsigned wrap is not silently interpreted as a valid interval. */
    assert(!ric_seq_internal_threshold_offset(UINT32_MAX - 2u, 8u, 2u, &at));
    return 0;
}
