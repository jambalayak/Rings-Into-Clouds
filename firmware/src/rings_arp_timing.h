#ifndef RIC_RINGS_ARP_TIMING_H
#define RIC_RINGS_ARP_TIMING_H

#include <stdint.h>

/* The first held key uses this sentinel to request an immediate ARP fire. */
#define RIC_ARP_START_SENTINEL 0x0FFFFFFFu

typedef struct {
    uint8_t initialized;
    uint8_t rate;
    uint8_t swing;
} ric_arp_timing_config_t;

enum {
    RIC_ARP_TIMING_INVALID = -1,
    RIC_ARP_TIMING_UNCHANGED = 0,
    RIC_ARP_TIMING_INITIALIZED = 1,
    RIC_ARP_TIMING_REBASED = 2
};

/*
 * Observe the effective ARP interval configuration at a block boundary.
 *
 * Policy: a RATE or SWING change starts a fresh interval (phase zero), which
 * prevents old accumulated phase from being drained against a shorter new
 * interval. The first-held-note sentinel is preserved so its immediate
 * trigger is not lost. External fractional clock remainder is reset only when RATE changes,
 * because SWING does not affect the division-dependent conversion.
 *
 * The currently sounding note's gate countdown is intentionally not changed.
 * On invalid input, no state or output is modified.
 */
static inline int ric_arp_timing_observe(
    ric_arp_timing_config_t *config,
    uint32_t rate,
    uint32_t swing,
    uint32_t *phase,
    uint32_t *external_grid_remainder)
{
    if (!config || !phase || !external_grid_remainder ||
        rate > 9u || swing > 100u)
        return RIC_ARP_TIMING_INVALID;

    if (!config->initialized) {
        config->rate = (uint8_t)rate;
        config->swing = (uint8_t)swing;
        config->initialized = 1u;
        return RIC_ARP_TIMING_INITIALIZED;
    }

    if (config->rate == rate && config->swing == swing)
        return RIC_ARP_TIMING_UNCHANGED;

    {
        uint8_t rate_changed = (uint8_t)(config->rate != rate);
        config->rate = (uint8_t)rate;
        config->swing = (uint8_t)swing;
        if (*phase != RIC_ARP_START_SENTINEL)
            *phase = 0u;
        /* Swing changes interval timing but not the external clock's
         * division-dependent sample conversion. Preserve its fractional carry. */
        if (rate_changed)
            *external_grid_remainder = 0u;
    }
    return RIC_ARP_TIMING_REBASED;
}

/*
 * Explicit transport/project reset. Call only at a quiescent block boundary
 * (or while the audio IRQ is masked); unlike observe(), this deliberately
 * clears phase and external fractional conversion state.
 */
static inline int ric_arp_timing_reset(
    ric_arp_timing_config_t *config,
    uint32_t *phase,
    uint32_t *external_grid_remainder)
{
    if (!config || !phase || !external_grid_remainder)
        return 0;
    config->initialized = 0u;
    config->rate = 0u;
    config->swing = 0u;
    *phase = 0u;
    *external_grid_remainder = 0u;
    return 1;
}

#endif
