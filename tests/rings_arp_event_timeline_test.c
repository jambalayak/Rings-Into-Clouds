#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_arp_event_timeline.h"

int main(void)
{
    ric_arp_timeline_crossing_t events[RIC_ARP_TIMELINE_MAX_CROSSINGS];
    uint32_t count = 99u, phase_after = 99u, next_index = 99u, at = 99u;

    /* The production ARP's first-fire sentinel emits once at offset zero,
     * resets phase, and bypasses external-clock crossing handling. */
    assert(ric_arp_timeline_collect_with_index_advance(
        0x0FFFFFFFu, 64u, 40u, 10u, 0xFFFFFFFFu, 1u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 1u && events[0].sample_offset == 0u &&
           events[0].phase_threshold == 0u &&
           events[0].step_index == 0xFFFFFFFFu &&
           phase_after == 0u && next_index == 0u);
    /* If the held-note list is empty, the sentinel still resets phase but
     * arp_idx remains unchanged, matching arp_fire()'s conditional advance. */
    assert(ric_arp_timeline_collect_with_index_advance(
        0x0FFFFFFFu, 64u, 40u, 10u, 0xFFFFFFFFu, 0u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 1u && phase_after == 0u && next_index == 0xFFFFFFFFu);

    /* The same first-fire sentinel bypasses external phase mapping too:
     * the held-key transition is immediate even inside a MIDI clock segment. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 0u;
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            12000u, 24000u, 0u, 16u, 32u, 64u, 0u));
        assert(ric_arp_timeline_collect_with_index_advance(
            0x0FFFFFFFu, segment.phase_advance, 40u, 10u,
            0xFFFFFFFFu, 1u, 64u, &segment, events,
            RIC_ARP_TIMELINE_MAX_CROSSINGS,
            &count, &phase_after, &next_index));
        assert(count == 1u && events[0].sample_offset == 0u &&
               events[0].phase_threshold == 0u && phase_after == 0u &&
               next_index == 0u);
    }

    /* Internal clock: 30, 50, 30 sample alternating intervals. Two crossings
     * occur in this block; residual phase and next parity are retained. */
    assert(ric_arp_timeline_collect(0u, 100u, 40u, 10u, 0u, 128u,
        0, events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 2u && phase_after == 20u && next_index == 2u);
    assert(events[0].phase_threshold == 30u &&
           events[0].sample_offset == 30u && events[0].step_index == 0u);
    assert(events[1].phase_threshold == 80u &&
           events[1].sample_offset == 80u && events[1].step_index == 1u);

    /* ARP's index advances only when arp_list() is non-empty. Empty-list
     * crossings consume phase but retain the same swing parity. */
    assert(ric_arp_timeline_collect_with_index_advance(
        0u, 100u, 40u, 10u, 0u, 0u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 3u && phase_after == 10u && next_index == 0u);
    assert(events[0].phase_threshold == 30u &&
           events[1].phase_threshold == 60u &&
           events[2].phase_threshold == 90u);
    assert(events[0].step_index == 0u &&
           events[1].step_index == 0u &&
           events[2].step_index == 0u);

    /* If keys become playable after empty-list crossings, the carried
     * phase remains relative to the unchanged ARP index. */
    assert(ric_arp_timeline_collect_with_index_advance(
        phase_after, 20u, 40u, 10u, next_index, 1u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 1u && events[0].sample_offset == 20u &&
           events[0].step_index == 0u && phase_after == 0u &&
           next_index == 1u);

    /* With a playable note list, each crossing advances the ARP index and
     * therefore alternates the following swing duration. */
    assert(ric_arp_timeline_collect_with_index_advance(
        0u, 100u, 40u, 10u, 0u, 1u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 2u && phase_after == 20u && next_index == 2u);
    assert(events[0].phase_threshold == 30u &&
           events[1].phase_threshold == 80u);

    /* A short second block completes the third (long) interval from the
     * residual phase, without resetting the alternating step parity. */
    assert(ric_arp_timeline_collect(phase_after, 10u, 40u, 10u,
        next_index, 128u, 0, events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 1u && phase_after == 0u && next_index == 3u);
    assert(events[0].phase_threshold == 10u &&
           events[0].sample_offset == 10u && events[0].step_index == 2u);

    /* External clock: map all crossings through the captured fractional grid
     * segment, preserving physical sample positions and end exclusivity. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 0u;
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            18000u, 24001u, 0u, 0u, 128u, 128u, 0u));
        assert(segment.phase_advance == 18000u);
        assert(ric_arp_timeline_collect(0u, segment.phase_advance,
            6000u, 1000u, 0u, 128u, &segment, events,
            RIC_ARP_TIMELINE_MAX_CROSSINGS, &count,
            &phase_after, &next_index));
        assert(count == 3u && phase_after == 1000u && next_index == 3u);
        assert(events[0].phase_threshold == 5000u);
        assert(events[1].phase_threshold == 12000u);
        assert(events[2].phase_threshold == 17000u);
        assert(events[0].sample_offset < events[1].sample_offset);
        assert(events[1].sample_offset < events[2].sample_offset);
        assert(events[2].sample_offset < 128u);
    }

    /* External-clock empty-list case: every crossing uses the same
     * ARP index/parity, while physical positions still use the captured grid. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 0u;
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            18000u, 24001u, 0u, 0u, 128u, 128u, 0u));
        assert(ric_arp_timeline_collect_with_index_advance(
            0u, segment.phase_advance, 6000u, 1000u, 6u, 0u, 128u,
            &segment, events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
            &count, &phase_after, &next_index));
        assert(count == 3u && phase_after == 3000u && next_index == 6u);
        assert(events[0].step_index == 6u &&
               events[1].step_index == 6u &&
               events[2].step_index == 6u);
        assert(events[0].phase_threshold == 5000u &&
               events[1].phase_threshold == 10000u &&
               events[2].phase_threshold == 15000u);
        assert(events[0].sample_offset < events[1].sample_offset &&
               events[1].sample_offset < events[2].sample_offset);
    }

    /* A block-end crossing is deferred, never rounded into the last sample. */
    assert(ric_arp_timeline_collect(0u, 100u, 50u, 0u, 0u, 100u,
        0, events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 1u && events[0].sample_offset == 50u &&
           phase_after == 50u && next_index == 1u);
    /* The deferred boundary fires at offset zero of the following block. */
    assert(ric_arp_timeline_collect(phase_after, 1u, 50u, 0u,
        next_index, 100u, 0, events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 1u && events[0].sample_offset == 0u &&
           events[0].step_index == 1u && phase_after == 1u &&
           next_index == 2u);

    count = 77u; phase_after = 88u; next_index = 99u;
    assert(!ric_arp_timeline_collect_with_index_advance(
        0u, 10u, 40u, 10u, 0u, 2u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 77u && phase_after == 88u && next_index == 99u);

    count = 77u; phase_after = 88u; next_index = 99u;
    assert(!ric_arp_timeline_collect_with_index_advance(
        0u, 1u, 0xFFFFFFFFu, 0x7FFFFFFFu, 0u, 1u, 128u, 0,
        events, RIC_ARP_TIMELINE_MAX_CROSSINGS,
        &count, &phase_after, &next_index));
    assert(count == 77u && phase_after == 88u && next_index == 99u);

    /* Capacity failure is atomic: no partial crossing list or output state. */
    count = 77u; phase_after = 88u; next_index = 99u;
    assert(!ric_arp_timeline_collect(0u, 100u, 20u, 0u, 0u, 128u,
        0, events, 1u, &count, &phase_after, &next_index));
    assert(count == 77u && phase_after == 88u && next_index == 99u);

    /* Gate expiry uses wall-clock sample offsets, not external phase units.
     * An expiry exactly at block end is deferred to the next block. */
    assert(ric_arp_timeline_gate_expiry(30u, 20u, 128u, &at) && at == 50u);
    at = 99u;
    assert(!ric_arp_timeline_gate_expiry(108u, 20u, 128u, &at) && at == 99u);
    assert(!ric_arp_timeline_gate_expiry(20u, 0u, 128u, &at) && at == 99u);

    puts("Rings ARP event timeline: PASS");
    return 0;
}
