/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: isolated Marbles-to-Rings modulation routing model.
 * Normalised control-rate arithmetic only; no live Rings/DSP calls.
 */
#ifndef RIC_MARBLES_ROUTING_H
#define RIC_MARBLES_ROUTING_H
#include <stdint.h>

#define MARBLES_ROUTE_STRUM 6u
#define MARBLES_ROUTE_CLOCK 7u
#define MARBLES_ROUTE_AMOUNT_MAX 32767u

enum {
    MARBLES_ROUTE_OFF,
    MARBLES_ROUTE_PITCH,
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
enum { MARBLES_TRIGGER_T1, MARBLES_TRIGGER_T3, MARBLES_TRIGGER_T2,
       MARBLES_TRIGGER_COUNT };
enum { MARBLES_TRIGGER_MASK_T1 = 1u, MARBLES_TRIGGER_MASK_T3 = 4u };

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
    /* X1 and X2 independently sum into the one Rings pitch input. */
    r->lane[MARBLES_LANE_X1].destination = MARBLES_ROUTE_PITCH;
    r->lane[MARBLES_LANE_X1].amount = 16384u;
    r->lane[MARBLES_LANE_X2].destination = MARBLES_ROUTE_PITCH;
    r->lane[MARBLES_LANE_X2].amount = 8192u;
    r->lane[MARBLES_LANE_X3].destination = MARBLES_ROUTE_STRUCTURE;
    r->lane[MARBLES_LANE_X3].amount = 16384u;
    r->lane[MARBLES_LANE_Y].destination = MARBLES_ROUTE_BRIGHTNESS;
    r->lane[MARBLES_LANE_Y].amount = 16384u;
    r->trigger_destination[0] = MARBLES_ROUTE_STRUM;
    r->trigger_destination[1] = MARBLES_ROUTE_STRUM;
}
/* STRUM is deliberately a trigger-only destination, not a continuous parameter. */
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
/* T1/T3 are gate outputs and may route to Rings strum. T2 is the
 * dedicated master clock and cannot be reassigned as a trigger destination. */
static inline int marbles_routing_set_trigger(marbles_routing_t *r,
    uint8_t trigger, uint8_t destination)
{
    uint8_t index;
    if (!r || (trigger != MARBLES_TRIGGER_T1 && trigger != MARBLES_TRIGGER_T3) ||
        (destination != MARBLES_ROUTE_OFF && destination != MARBLES_ROUTE_STRUM))
        return 0;
    index = trigger == MARBLES_TRIGGER_T1 ? 0u : 1u;
    r->trigger_destination[index] = destination;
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
static inline int16_t marbles_routing_apply(const marbles_route_lane_t *lane,
    int16_t source, int16_t base)
{
    int32_t value = (int32_t)base + marbles_routing_modulation(lane, source);
    if (value > 32767) value = 32767;
    if (value < -32768) value = -32768;
    return (int16_t)value;
}
static inline int16_t marbles_routing_clamp_q15(int32_t value)
{
    if (value > 32767) value = 32767;
    if (value < -32768) value = -32768;
    return (int16_t)value;
}
/* Every continuous lane assigned to PITCH is summed after independent
 * amount/polarity scaling. Defaults still use X1 and X2. */
static inline int16_t marbles_routing_pitch_modulation(
    const marbles_routing_t *r, int16_t x1, int16_t x2)
{
    int32_t sum = 0;
    if (!r) return 0;
    if (r->lane[MARBLES_LANE_X1].destination == MARBLES_ROUTE_PITCH)
        sum += marbles_routing_modulation(&r->lane[MARBLES_LANE_X1], x1);
    if (r->lane[MARBLES_LANE_X2].destination == MARBLES_ROUTE_PITCH)
        sum += marbles_routing_modulation(&r->lane[MARBLES_LANE_X2], x2);
    return marbles_routing_clamp_q15(sum);
}
/* Extended form used by the full adapter: all four lanes can target pitch. */
static inline int16_t marbles_routing_pitch_modulation_all(
    const marbles_routing_t *r, int16_t x1, int16_t x2, int16_t x3, int16_t y)
{
    int32_t sum = 0;
    if (!r) return 0;
    if (r->lane[MARBLES_LANE_X1].destination == MARBLES_ROUTE_PITCH)
        sum += marbles_routing_modulation(&r->lane[MARBLES_LANE_X1], x1);
    if (r->lane[MARBLES_LANE_X2].destination == MARBLES_ROUTE_PITCH)
        sum += marbles_routing_modulation(&r->lane[MARBLES_LANE_X2], x2);
    if (r->lane[MARBLES_LANE_X3].destination == MARBLES_ROUTE_PITCH)
        sum += marbles_routing_modulation(&r->lane[MARBLES_LANE_X3], x3);
    if (r->lane[MARBLES_LANE_Y].destination == MARBLES_ROUTE_PITCH)
        sum += marbles_routing_modulation(&r->lane[MARBLES_LANE_Y], y);
    return marbles_routing_clamp_q15(sum);
}
/* Convert the summed Q15 pitch CV to a signed Q8-semitone offset.
 * span_semitones is the maximum magnitude at either Q15 endpoint; cap at 48. */
static inline int16_t marbles_routing_pitch_offset_q8(
    const marbles_routing_t *r, int16_t x1, int16_t x2,
    uint8_t span_semitones)
{
    int32_t q15 = marbles_routing_pitch_modulation(r, x1, x2);
    int32_t span = span_semitones > 48u ? 48u : span_semitones;
    return (int16_t)((q15 * span * 256) / 32768);
}
/* Four-lane pitch conversion for the assignable modulation matrix. */
static inline int16_t marbles_routing_pitch_offset_q8_all(
    const marbles_routing_t *r, int16_t x1, int16_t x2, int16_t x3, int16_t y,
    uint8_t span_semitones)
{
    int32_t q15 = marbles_routing_pitch_modulation_all(r, x1, x2, x3, y);
    int32_t span = span_semitones > 48u ? 48u : span_semitones;
    return (int16_t)((q15 * span * 256) / 32768);
}
/* Optional pitch quantiser. pitch_q8 is semitones in signed Q8; ties choose the lower note. scale_mask
 * uses bits 0..11 relative to root. Empty masks bypass quantisation. */
static inline int16_t marbles_routing_quantize_pitch_q8(
    int16_t pitch_q8, uint8_t root, uint16_t scale_mask)
{
    int32_t semitone, best, distance = 0x7fffffff;
    int32_t rem, octave, candidate, i;
    if (!(scale_mask & 0x0fffu)) return pitch_q8;
    root %= 12u;
    semitone = pitch_q8 >= 0 ? ((int32_t)pitch_q8 + 128) / 256 :
                              ((int32_t)pitch_q8 - 128) / 256;
    octave = semitone / 12;
    rem = semitone % 12;
    if (rem < 0) { rem += 12; --octave; }
    best = semitone;
    for (i = -12; i <= 12; ++i) {
        candidate = semitone + i;
        rem = (candidate - (int32_t)root) % 12;
        if (rem < 0) rem += 12;
        if (scale_mask & (1u << rem)) {
            int32_t d = candidate * 256 - (int32_t)pitch_q8;
            if (d < 0) d = -d;
            if (d < distance) { distance = d; best = candidate; }
        }
    }
    if (best * 256 > 32767) return 32767;
    if (best * 256 < -32768) return -32768;
    return (int16_t)(best * 256);
}
/* T2 always denotes the master clock; only T1/T3 can route to strum. */
typedef struct {
    uint32_t sample_offset;
    uint8_t source_mask;
} marbles_strum_event_t;

/* Merge T1/T3 rising events without losing source identity. Events at the
 * same sample offset share a mask. The consumer must preserve both source
 * identities and apply the documented coincident-trigger policy (one
 * physical strum by default); it must not blindly double-dispatch the mask.
 * Different offsets remain ordered. */
static inline uint8_t marbles_routing_collect_strums(
    const marbles_routing_t *r, uint8_t t1, uint32_t t1_offset,
    uint8_t t3, uint32_t t3_offset, uint32_t block_samples,
    marbles_strum_event_t *events, uint8_t capacity)
{
    uint8_t count = 0u;
    if (!r || !events || !capacity || !block_samples) return 0u;
    if (t1 && r->trigger_destination[0] == MARBLES_ROUTE_STRUM) {
        if (t1_offset >= block_samples) return 0u;
        events[count].sample_offset = t1_offset;
        events[count++].source_mask = MARBLES_TRIGGER_MASK_T1;
    }
    if (t3 && r->trigger_destination[1] == MARBLES_ROUTE_STRUM) {
        if (t3_offset >= block_samples) return 0u;
        if (count && events[0].sample_offset == t3_offset) {
            events[0].source_mask |= MARBLES_TRIGGER_MASK_T3;
        } else {
            if (count >= capacity) return 0u;
            events[count].sample_offset = t3_offset;
            events[count++].source_mask = MARBLES_TRIGGER_MASK_T3;
        }
    }
    if (count == 2u && events[1].sample_offset < events[0].sample_offset) {
        marbles_strum_event_t tmp = events[0];
        events[0] = events[1];
        events[1] = tmp;
    }
    return count;
}
static inline uint8_t marbles_routing_trigger_destination(
    const marbles_routing_t *r, uint8_t trigger)
{
    if (trigger == MARBLES_TRIGGER_T2) return MARBLES_ROUTE_CLOCK;
    if (!r || (trigger != MARBLES_TRIGGER_T1 && trigger != MARBLES_TRIGGER_T3))
        return MARBLES_ROUTE_OFF;
    return r->trigger_destination[trigger == MARBLES_TRIGGER_T1 ? 0u : 1u];
}
#endif
