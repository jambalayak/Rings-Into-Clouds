/* SPDX-License-Identifier: GPL-3.0-only
 * Rings Into Clouds: mutually exclusive Rings sequencer-source selector. */
#ifndef RIC_RINGS_SEQUENCER_SOURCE_H
#define RIC_RINGS_SEQUENCER_SOURCE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    RIC_RINGS_SEQUENCER_STANDARD = 0,
    RIC_RINGS_SEQUENCER_MARBLES = 1
};

/* Independent routing snapshot: one bit per destination, 0 = Standard,
 * 1 = Marbles. All eight combinations are valid. This is a pure routing
 * representation; producer publication and event dispatch are separate. */
enum {
    RIC_ROUTING_PITCH = 1u,
    RIC_ROUTING_STRUM = 2u,
    RIC_ROUTING_DRUMS = 4u,
    RIC_ROUTING_MASK = 7u
};

static inline int ric_routing_valid(uint8_t routing)
{
    return (routing & ~RIC_ROUTING_MASK) == 0u;
}

static inline uint8_t ric_routing_source(uint8_t routing, uint8_t destination)
{
    return (routing & destination) ? RIC_RINGS_SEQUENCER_MARBLES
                                   : RIC_RINGS_SEQUENCER_STANDARD;
}

/* destination must be exactly one RIC_ROUTING_* destination bit.
 * Invalid inputs leave the snapshot unchanged. */
static inline uint8_t ric_routing_with_source(uint8_t routing,
                                              uint8_t destination,
                                              uint8_t source)
{
    if (!ric_routing_valid(routing) ||
        (destination != RIC_ROUTING_PITCH &&
         destination != RIC_ROUTING_STRUM &&
         destination != RIC_ROUTING_DRUMS) ||
        source > RIC_RINGS_SEQUENCER_MARBLES)
        return routing;
    return source == RIC_RINGS_SEQUENCER_MARBLES
        ? (uint8_t)(routing | destination)
        : (uint8_t)(routing & ~destination);
}

/* Requested snapshot, not necessarily applied to the current audio block. */
uint8_t ric_routing_requested_get(void);
/* Atomically change one destination; returns 0 for invalid arguments. */
int ric_routing_requested_set_source(uint8_t destination, uint8_t source);

uint8_t ric_rings_sequencer_source_get(void);
int ric_rings_sequencer_source_set(uint8_t source);

#ifdef __cplusplus
}
#endif
#endif
