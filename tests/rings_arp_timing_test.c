#include <assert.h>
#include <stdint.h>
#include "firmware/src/rings_arp_timing.h"

int main(void)
{
    ric_arp_timing_config_t config = {0u, 0u, 0u};
    uint32_t phase = 12345u;
    uint32_t remainder = 173u;

    /* First observation snapshots current settings without disturbing phase. */
    assert(ric_arp_timing_observe(&config, 9u, 100u, &phase, &remainder) ==
           RIC_ARP_TIMING_INITIALIZED);
    assert(phase == 12345u && remainder == 173u);

    /* Stable configuration leaves scheduler state untouched. */
    assert(ric_arp_timing_observe(&config, 9u, 100u, &phase, &remainder) ==
           RIC_ARP_TIMING_UNCHANGED);
    assert(phase == 12345u && remainder == 173u);

    /* RATE change clears stale phase and external fractional conversion state. */
    assert(ric_arp_timing_observe(&config, 3u, 100u, &phase, &remainder) ==
           RIC_ARP_TIMING_REBASED);
    assert(phase == 0u && remainder == 0u);

    /* SWING changes rebase interval phase but preserve RATE conversion carry. */
    phase = 400u; remainder = 91u;
    assert(ric_arp_timing_observe(&config, 3u, 99u, &phase, &remainder) ==
           RIC_ARP_TIMING_REBASED);
    assert(phase == 0u && remainder == 91u);
    phase = 400u; remainder = 91u;
    assert(ric_arp_timing_observe(&config, 3u, 100u, &phase, &remainder) ==
           RIC_ARP_TIMING_REBASED);
    assert(phase == 0u && remainder == 91u);

    /* Immediate first-note request survives a timing edit. RATE change clears carry. */
    phase = RIC_ARP_START_SENTINEL; remainder = 7u;
    assert(ric_arp_timing_observe(&config, 4u, 25u, &phase, &remainder) ==
           RIC_ARP_TIMING_REBASED);
    assert(phase == RIC_ARP_START_SENTINEL && remainder == 0u);

    /* A stable following block does not repeatedly rebase. */
    phase = 250u; remainder = 3u;
    assert(ric_arp_timing_observe(&config, 4u, 25u, &phase, &remainder) ==
           RIC_ARP_TIMING_UNCHANGED);
    assert(phase == 250u && remainder == 3u);

    /* Invalid inputs fail closed and do not mutate state. */
    phase = 99u; remainder = 11u;
    assert(ric_arp_timing_observe(&config, 10u, 25u, &phase, &remainder) ==
           RIC_ARP_TIMING_INVALID);
    assert(ric_arp_timing_observe(&config, 4u, 101u, &phase, &remainder) ==
           RIC_ARP_TIMING_INVALID);
    assert(ric_arp_timing_observe(0, 4u, 25u, &phase, &remainder) ==
           RIC_ARP_TIMING_INVALID);
    assert(ric_arp_timing_observe(&config, 4u, 25u, 0, &remainder) ==
           RIC_ARP_TIMING_INVALID);
    assert(ric_arp_timing_observe(&config, 4u, 25u, &phase, 0) ==
           RIC_ARP_TIMING_INVALID);
    assert(phase == 99u && remainder == 11u);

    /* Reproduce the formerly dangerous external-clock RATE-change burst.
     * The old slow-rate phase is almost 247k samples. A maximum external
     * block advance is 5,512 samples; at the new fastest rate and 100 swing,
     * the shortest interval is 827 samples. Rebase must discard old phase
     * before the new block is accumulated, leaving only the current block's
     * bounded number of fires (not the former ~305-fire burst). */
    {
        uint32_t fires = 0u;
        uint32_t period = 1378u;
        uint32_t swing = period * 100u / 250u;
        uint32_t duration = period - swing;
        phase = 246959u;
        remainder = 173u;
        config.initialized = 1u;
        config.rate = 9u;
        config.swing = 100u;
        assert(ric_arp_timing_observe(&config, 3u, 100u,
                                      &phase, &remainder) ==
               RIC_ARP_TIMING_REBASED);
        assert(phase == 0u && remainder == 0u);
        phase += 5512u;
        while (phase >= duration) {
            phase -= duration;
            ++fires;
        }
        assert(fires == 6u);
        assert(fires < 305u);
        assert(phase < duration);
    }

    /* The real external ARP alternates long/short durations by arp_idx.
     * Check both possible starting parities. Six fires is a conservative
     * envelope (all intervals assumed shortest); the alternating scheduler
     * must stay within it. Each fire costs at most one grouped release and
     * one grouped onset, plus at most one release at each block edge. */
    {
        uint32_t start_parity;
        uint32_t period = 1378u, swing = period * 100u / 250u;
        for (start_parity = 0u; start_parity < 2u; ++start_parity) {
            uint32_t phase = 5512u, idx = start_parity, fires = 0u;
            uint32_t duration = idx ? period + swing : period - swing;
            while (phase >= duration) {
                phase -= duration;
                ++fires;
                idx ^= 1u;
                duration = idx ? period + swing : period - swing;
            }
            assert(fires <= 6u);
            assert(fires * 2u + 2u <= 14u);
        }
    }

    /* Project/transport reset clears phase and fractional clock state and
     * forces the next block to snapshot the restored parameters. */
    assert(ric_arp_timing_reset(&config, &phase, &remainder));
    assert(!config.initialized && phase == 0u && remainder == 0u);
    phase = 700u; remainder = 19u;
    assert(ric_arp_timing_observe(&config, 7u, 40u, &phase, &remainder) ==
           RIC_ARP_TIMING_INITIALIZED);
    assert(phase == 700u && remainder == 19u);

    /* Project restore with an unchanged RATE must still clear stale phase.
     * Re-observing the same saved RATE/SWING after reset is initialization,
     * not an unchanged-config fast path. */
    config.initialized = 1u;
    config.rate = 7u;
    config.swing = 40u;
    phase = 123456u;
    remainder = 87u;
    assert(ric_arp_timing_reset(&config, &phase, &remainder));
    assert(phase == 0u && remainder == 0u);
    assert(ric_arp_timing_observe(&config, 7u, 40u, &phase, &remainder) ==
           RIC_ARP_TIMING_INITIALIZED);
    assert(phase == 0u && remainder == 0u);

    assert(!ric_arp_timing_reset(0, &phase, &remainder));
    assert(!ric_arp_timing_reset(&config, 0, &remainder));
    assert(!ric_arp_timing_reset(&config, &phase, 0));

    return 0;
}
