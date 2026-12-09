/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: isolated Marbles-to-Rings modulation routing model.
 * Normalised control-rate arithmetic only; no live Rings/DSP calls.
 */
#ifndef RIC_MARBLES_ROUTING_H
#define RIC_MARBLES_ROUTING_H
#include <stdint.h>

enum {
    MARBLES_ROUTE_OFF,
    MARBLES_ROUTE_FREQUENCY,
    MARBLES_ROUTE_PITCH_OFFSET,
    MARBLES_ROUTE_STRUCTURE,
    MARBLES_ROUTE_BRIGHTNESS,
    MARBLES_ROUTE_DAMPING,
    MARBLES_ROUTE_POSITION,
    MARBLES_ROUTE_DEST_COUNT
};
enum { MARBLES_POLARITY_POSITIVE, MARBLES_POLARITY_NEGATIVE,
       MARBLES_POLARITY_BIPOLAR, MARBLES_POLARITY_COUNT };
enum { MARBLES_LANE_X1, MARBLES_LANE_X2, MARBLES_LANE_X3,
       MARBLES_LANE_Y, MARBLES_LANE_COUNT };
enum { MARBLES_TRIGGER_T1, MARBLES_TRIGGER_T2, MARBLES_TRIGGER_T3,
       MARBLES_TRIGGER_COUNT };
#define MARBLES_ROUTE_AMOUNT_MAX 32767u

typedef struct {
    uint8_t destination;
    uint8_t polarity;
    uint16_t amount;
} marbles_route_lane_t;
typedef struct {
    marbles_route_lane_t lane[MARBLES_LANE_COUNT];
    uint8_t trigger_destination[2];
} marbles_routing_t;

static inline void marbles_routing_init(marbles_routing_t *r)
{
    uint32_t i;
    if (!r) return;
    for (i=0u;i<MARBLES_LANE_COUNT;i++) {
        r->lane[i].destination = MARBLES_ROUTE_OFF;
        r->lane[i].polarity = MARBLES_POLARITY_BIPOLAR;
        r->lane[i].amount = 0u;
    }
    r->lane[MARBLES_LANE_X1].destination = MARBLES_ROUTE_FREQUENCY;
    r->lane[MARBLES_LANE_X1].amount = 16384u;
    r->lane[MARBLES_LANE_X2].destination = MARBLES_ROUTE_PITCH_OFFSET;
    r->lane[MARBLES_LANE_X2].amount = 8192u;
    r->lane[MARBLES_LANE_X3].destination = MARBLES_ROUTE_STRUCTURE;
    r->lane[MARBLES_LANE_X3].amount = 16384u;
    r->lane[MARBLES_LANE_Y].destination = MARBLES_ROUTE_BRIGHTNESS;
    r->lane[MARBLES_LANE_Y].amount = 16384u;
    r->trigger_destination[0] = MARBLES_ROUTE_STRUM;
    r->trigger_destination[1] = MARBLES_ROUTE_STRUM;
}
/* STRUM is deliberately a trigger-only destination, not a continuous parameter. */
#undef MARBLES_ROUTE_STRUM
#define MARBLES_ROUTE_STRUM 7u
static inline int marbles_routing_set_lane(marbles_routing_t *r, uint8_t lane,
    uint8_t destination, uint16_t amount, uint8_t polarity)
{
    if (!r || lane >= MARBLES_LANE_COUNT ||
        destination >= MARBLES_ROUTE_DEST_COUNT ||
        polarity >= MARBLES_POLARITY_COUNT) return 0;
    r->lane[lane].destination = destination;
    r->lane[lane].amount = amount > MARBLES_ROUTE_AMOUNT_MAX ?
        MARBLES_ROUTE_AMOUNT_MAX : amount;
    r->lane[lane].polarity = polarity;
    return 1;
}
static inline int marbles_routing_set_trigger(marbles_routing_t *r,
    uint8_t trigger, uint8_t destination)
{
    if (!r || trigger >= 2u ||
        (destination != MARBLES_ROUTE_OFF && destination != MARBLES_ROUTE_STRUM))
        return 0;
    r->trigger_destination[trigger] = destination;
    return 1;
}
/* Returns signed Q15 modulation. Positive/negative polarity select one half
 * of the source range; bipolar preserves its signed range. */
static inline int16_t marbles_routing_modulation(const marbles_route_lane_t *lane,
    int16_t source)
{
    int32_t v, scaled;
    if (!lane || lane->destination == MARBLES_ROUTE_OFF || !lane->amount) return 0;
    v = source;
    if (lane->polarity == MARBLES_POLARITY_POSITIVE)
        v = v > 0 ? v : 0;
    else if (lane->polarity == MARBLES_POLARITY_NEGATIVE)
        v = v < 0 ? v : 0;
    else if (lane->polarity != MARBLES_POLARITY_BIPOLAR) return 0;
    scaled = (v * (int32_t)lane->amount) / 32767;
    if (scaled > 32767) scaled = 32767;
    if (scaled < -32768) scaled = -32768;
    return (int16_t)scaled;
}
/* Add modulation to a normalised base parameter, saturating at signed Q15 limits.
 * Caller applies the result to a parameter snapshot at a safe control boundary. */
static inline int16_t marbles_routing_apply(const marbles_route_lane_t *lane,
    int16_t source, int16_t base)
{
    int32_t value = (int32_t)base + marbles_routing_modulation(lane, source);
    if (value > 32767) value = 32767;
    if (value < -32768) value = -32768;
    return (int16_t)value;
}
/* T3 is always the master clock; only T1/T2 can be routed to Rings strum. */
static inline uint8_t marbles_routing_trigger_destination(
    const marbles_routing_t *r, uint8_t trigger)
{
    if (trigger == MARBLES_TRIGGER_T3) return MARBLES_ROUTE_CLOCK;
    if (!r || trigger >= 2u) return MARBLES_ROUTE_OFF;
    return r->trigger_destination[trigger];
}
#define MARBLES_ROUTE_CLOCK 8u
#endif
