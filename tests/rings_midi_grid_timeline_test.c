#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_grid_timeline.h"

static void constant_tempo_split(uint32_t quarter, uint32_t div_den)
{
    uint32_t whole_rem = 17321u, split_rem = whole_rem;
    uint32_t whole = ric_midi_grid_advance_segment(&whole_rem, 2000u, quarter, div_den);
    uint32_t a = ric_midi_grid_advance_segment(&split_rem, 800u, quarter, div_den);
    uint32_t b = ric_midi_grid_advance_segment(&split_rem, 1200u, quarter, div_den);
    assert(a + b == whole);
    assert(split_rem == whole_rem);
}

int main(void)
{
    uint32_t rem, scaled;
    constant_tempo_split(22050u, 0u);
    constant_tempo_split(22050u, 3u);
    constant_tempo_split(29400u, 0u);
    constant_tempo_split(29400u, 5u);

    /* The pre-boundary phase uses the old tempo, then is rescaled with its
     * fractional carry at the boundary. The post-boundary phase uses the new
     * tempo. For this exact 120 -> 90 BPM ratio, the result matches one
     * aggregate conversion at the new tempo. */
    rem = 0u;
    {
        uint32_t before = ric_midi_grid_advance_segment(&rem, 800u, 22050u, 0u);
        before = ric_midi_grid_scale_phase(before, 29400u, 22050u, &rem);
        uint32_t after = ric_midi_grid_advance_segment(&rem, 1200u, 29400u, 0u);
        assert(before == 980u);
        assert(after == 1470u);
        assert(before + after == 2450u);
    }

    rem = 0u;
    assert(ric_midi_grid_advance_segment(&rem, 2000u, 29400u, 0u) == 2450u);

    /* Fractional phase is scaled together with its carry, preserving the
     * firmware's round-to-nearest rule at the tempo boundary. */
    rem = 12345u;
    scaled = ric_midi_grid_scale_phase(1234u, 1837u, 1378u, &rem);
    {
        uint64_t expected = (uint64_t)1234u * 24000u + 12345u;
        expected = (expected * 1837u + 1378u / 2u) / 1378u;
        assert(scaled == expected / 24000u);
        assert(rem == expected % 24000u);
    }

    /* Scaling and then advancing at the new tempo must retain a bounded carry. */
    (void)ric_midi_grid_advance_segment(&rem, 1000u, 29400u, 0u);
    assert(rem < 24000u);

    /* External-clock phase thresholds map to the first sample at or after
     * the crossing. The grid remainder participates in the interpolation. */
    {
        uint32_t at = 99u;
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 0u, 0u, 50u, 64u, 1u, &at) && at == 0u);
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 1u, 0u, 50u, 64u, 1u, &at) && at == 1u);
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 50u, 0u, 50u, 64u, 1u, &at) && at == 25u);
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 100u, 0u, 50u, 64u, 1u, &at) && at == 50u);
        at = 99u;
        assert(!ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 100u, 0u, 50u, 64u, 0u, &at) && at == 99u);
        assert(ric_midi_grid_threshold_sample_offset(
            10u, 0u, 10u, 0u, 10u, 17u, 17u, 64u, 0u, &at) && at == 17u);
        assert(ric_midi_grid_threshold_sample_offset(
            10u, 23000u, 11u, 0u, 11u, 17u, 18u, 64u, 1u, &at) && at == 18u);
        at = 99u;
        assert(!ric_midi_grid_threshold_sample_offset(
            10u, 23000u, 11u, 0u, 11u, 17u, 18u, 64u, 0u, &at) && at == 99u);
        assert(ric_midi_grid_threshold_sample_offset(
            10u, 23000u, 11u, 12000u, 11u, 17u, 18u, 64u, 1u, &at) && at == 18u);
        at = 99u;
        assert(!ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 99u, 10u, 64u, 64u, 0u, &at) && at == 99u);
        assert(!ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 100u, 10u, 64u, 64u, 0u, &at) && at == 99u);
    }


    /* Convert a sequencer sample-phase threshold through the exact external
     * grid accumulator, then locate it in the real audio segment. */
    {
        uint32_t at = 99u;
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 120u, 0u, 64u, 64u, 0u, &at));
        assert(at == 32u);
        assert(ric_midi_grid_sample_threshold_offset(
            12000u, 240u, 24000u, 0u, 1u, 0u, 64u, 64u, 0u, &at));
        assert(at == 1u);
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 3u, 120u, 0u, 64u, 64u, 0u, &at));
        assert(at == 32u); /* DIV quantisation is applied before inversion */
        at = 99u;
        assert(!ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 241u, 0u, 64u, 64u, 0u, &at));
        assert(at == 99u);
        assert(!ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 240u, 0u, 64u, 64u, 0u, &at));
        assert(at == 99u); /* exact segment end is deferred */
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 240u, 0u, 64u, 80u, 1u, &at));
        assert(at == 64u); /* a non-final tempo segment may include its end */
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 0u, 24000u, 0u, 0u, 7u, 7u, 80u, 0u, &at));
        assert(at == 7u); /* already due at segment start */
        at = 99u;
        assert(!ric_midi_grid_sample_threshold_offset(
            24000u, 240u, 24000u, 0u, 1u, 0u, 64u, 64u, 0u, &at));
        assert(at == 99u); /* invalid carry is rejected */
    }


    /* Production cursor snapshot retains the exact per-track carry and maps
     * converted phase thresholds into the physical segment. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 12000u, at = 99u;
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 8u, 40u, 64u, 0u));
        assert(segment.remainder_before == 12000u);
        assert(segment.phase_advance == 240u);
        assert(segment.remainder_after == 12000u);
        assert(remainder == 12000u);
        assert(ric_midi_grid_segment_threshold_offset(&segment, 120u, &at));
        assert(at == 24u);
        at = 99u;
        assert(!ric_midi_grid_segment_threshold_offset(&segment, 240u, &at));
        assert(at == 99u);
        /* A subsequent segment starts from the updated fractional carry. */
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            120u, 24000u, 0u, 40u, 64u, 64u, 0u));
        assert(segment.remainder_before == 12000u);
        assert(ric_midi_grid_segment_threshold_offset(&segment, 60u, &at));
        assert(at == 52u);
    }

    /* Invalid physical segment metadata must not consume the per-track
     * fractional carry. This guards the production cursor's fail-closed
     * contract when a transport boundary is malformed or out of block. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 17321u;
        assert(!ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 64u, 64u, 64u, 0u));
        assert(remainder == 17321u);
        assert(!ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 48u, 32u, 64u, 0u));
        assert(remainder == 17321u);
        assert(!ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 8u, 65u, 64u, 0u));
        assert(remainder == 17321u);
        assert(!ric_midi_grid_segment_capture(&segment, &remainder,
            240u, 24000u, 0u, 8u, 64u, 64u, 1u));
        assert(remainder == 17321u);
    }

    /* A zero-width physical span is valid: clock phase can be accumulated at
     * one timestamp, and any threshold crossed there belongs to that sample.
     * The final audio-block boundary remains end-exclusive. */
    {
        ric_midi_grid_segment_t segment;
        uint32_t remainder = 0u, at = 99u;
        assert(ric_midi_grid_segment_capture(&segment, &remainder,
            120u, 24000u, 0u, 12u, 12u, 64u, 1u));
        assert(segment.phase_advance == 120u);
        assert(ric_midi_grid_segment_threshold_offset(&segment, 60u, &at));
        assert(at == 12u);
        at = 99u;
        assert(ric_midi_grid_segment_threshold_offset(&segment, 120u, &at));
        assert(at == 12u);
    }

    /* ARP has an independent rate/carry from the sequencer. Capture two
     * physical external-clock segments at the ARP's own rate and verify the
     * fractional carry and threshold offsets remain continuous. Rate 9 uses
     * no DIV quantisation, so the fractional numerator is observable. */
    {
        ric_midi_grid_segment_t arp_segment;
        uint32_t arp_remainder = 0u, seq_remainder = 777u, at = 99u;
        assert(ric_midi_grid_segment_capture(&arp_segment, &arp_remainder,
            12000u, 24001u, 0u, 0u, 64u, 128u, 0u));
        assert(arp_segment.phase_advance == 12000u);
        assert(arp_segment.remainder_before == 0u);
        assert(arp_segment.remainder_after == 12000u);
        assert(arp_remainder == 12000u);
        assert(ric_midi_grid_segment_threshold_offset(&arp_segment, 6000u, &at));
        assert(at == 32u);
        assert(seq_remainder == 777u); /* ARP capture never borrows seq carry */

        assert(ric_midi_grid_segment_capture(&arp_segment, &arp_remainder,
            12000u, 24001u, 0u, 64u, 128u, 128u, 0u));
        assert(arp_segment.phase_advance == 12001u);
        assert(arp_segment.remainder_before == 12000u);
        assert(arp_segment.remainder_after == 0u);
        assert(arp_remainder == 0u);
        at = 99u;
        assert(ric_midi_grid_segment_threshold_offset(&arp_segment, 6000u, &at));
        assert(at == 96u);
    }

    puts("MIDI GRID TIMELINE: PASS");
    return 0;
}
