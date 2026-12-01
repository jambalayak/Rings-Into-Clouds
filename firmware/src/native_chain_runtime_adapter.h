/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native song source -> frozen four-track runtime pattern adapter.
 * This is deliberately separate from slot loading and publication.
 */
#ifndef RIC_NATIVE_CHAIN_RUNTIME_ADAPTER_H
#define RIC_NATIVE_CHAIN_RUNTIME_ADAPTER_H
#include <stdint.h>
#include "core.h"
#include "native_chain_source.h"

typedef int (*ric_native_chain_motion_check_fn)(uint8_t project_track,
                                                  uint8_t param,
                                                  int8_t value,
                                                  void *context);
/* Motion callback result: 1 = retain, 0 = valid but not applicable to the
 * currently loaded instrument, -1 = malformed/invalid and reject the source. */

/* Validate the entire source and stage its filtered motion before touching any
 * destination. Once this returns success, the field-wise conversion below has
 * no remaining failure path. */
static inline int ric_native_chain_source_preflight(
    const ric_native_chain_source_t *src,
    ric_native_chain_motion_check_fn check_motion, void *context,
    ric_native_chain_source_t *src_mutable)
{
    ric_motion_project_state_t staged = {0};
    unsigned i, j;
    if (!src || !src_mutable || src != src_mutable || !check_motion ||
        src->timing[0].length < 1 || src->timing[0].length > 64 ||
        src->timing[0].division < 0 || src->timing[0].division > 9 ||
        src->timing[0].swing < 0 || src->timing[0].swing > 100 ||
        src->timing[0].gate < 1 || src->timing[0].gate > 127 ||
        src->timing[0].quantize > 1u ||
        src->timing[1].length < 1 || src->timing[1].length > 64 ||
        src->timing[1].division < 0 || src->timing[1].division > 9 ||
        src->timing[1].swing < 0 || src->timing[1].swing > 100 ||
        src->timing[1].gate < 1 || src->timing[1].gate > 127 ||
        src->timing[1].quantize > 1u ||
        (src->motion.on & (uint8_t)~((1u << PROJ_TRACK_RINGS) |
                                     (1u << PROJ_TRACK_DRUMS))) ||
        src->motion.count > MOTION_MAX)
        return 0;

    for (i = 0; i < RIC_SEQUENCE_STEP_COUNT; ++i) {
        const ric_sequence_step_t *s = &src->rings_step[i];
        const ric_native_chain_drum_step_t *d = &src->drums_step[i];
        if (s->n > 4u || s->time > 2u || s->velocity > 127u ||
            s->probability > 112u || s->hit || s->accent ||
            d->n > 4u || d->time > 2u || d->velocity > 127u ||
            d->probability > 112u || (d->accent & (uint8_t)~d->hit))
            return 0;
        for (j = 0; j < 4u; ++j)
            if (s->note[j] > 127u || d->note[j] > 127u)
                return 0;
    }

    for (i = 0; i < src->motion.count; ++i) {
        const ric_motion_event_t *e = &src->motion.event[i];
        uint8_t owner = (uint8_t)(e->place >> 6);
        uint8_t id = (uint8_t)(e->param & RIC_MOTION_ID_MASK);
        int keep;
        if ((owner != PROJ_TRACK_RINGS && owner != PROJ_TRACK_DRUMS) ||
            (e->place & 0x3fu) >= NSTEP || e->value < -64)
            return 0;
        keep = check_motion(owner, e->param, e->value, context);
        if (keep < 0)
            return 0;
        if (!keep)
            continue;
        if (staged.count >= RIC_MOTION_EVENT_MAX)
            return 0;
        for (j = 0; j < staged.count; ++j)
            if (staged.event[j].place == e->place &&
                (staged.event[j].param & RIC_MOTION_ID_MASK) == id)
                return 0;
        staged.event[staged.count].place = e->place;
        staged.event[staged.count].param = e->param;
        staged.event[staged.count].value = e->value;
        ++staged.count;
    }
    staged.on = src->motion.on;
    src_mutable->motion = staged;
    return 1;
}

/* Convert the already-preflighted, compacted native motion to the frozen
 * runtime layout. This is field-wise and cannot fail. */
static inline void ric_native_chain_motion_convert(
    const ric_native_chain_source_t *src, motion_store_t *out)
{
    unsigned i;
    out->count = src->motion.count;
    out->on = src->motion.on;
    out->rsv[0] = out->rsv[1] = 0;
    for (i = 0; i < src->motion.count; ++i) {
        out->event[i].place = src->motion.event[i].place;
        out->event[i].param = src->motion.event[i].param;
        out->event[i].value = src->motion.event[i].value;
    }
    for (; i < MOTION_MAX; ++i) {
        out->event[i].place = 0;
        out->event[i].param = 0;
        out->event[i].value = 0;
    }
}

/* Call only after preflight succeeds. No validation, callbacks, allocation or
 * storage reads occur here, so the caller can preflight all four sources first
 * and then deterministically fill the existing playback cache. */
static inline void ric_native_chain_source_convert(
    const ric_native_chain_source_t *src,
    step_t rings_steps[NSTEP], step_t drums_steps[NSTEP],
    int16_t rings_timing[4], int16_t drums_timing[4],
    uint8_t *rings_quantize, uint8_t *drums_quantize)
{
    unsigned i, j;
    for (i = 0; i < NSTEP; ++i) {
        const ric_sequence_step_t *s = &src->rings_step[i];
        const ric_native_chain_drum_step_t *d = &src->drums_step[i];
        step_t *rs = &rings_steps[i], *ds = &drums_steps[i];
        for (j = 0; j < 4u; ++j) {
            rs->note[j] = s->note[j];
            ds->note[j] = d->note[j];
        }
        rs->n = s->n; rs->time = s->time; rs->flags = s->flags;
        rs->vel = s->velocity; rs->hit = s->hit; rs->acc = s->accent;
        rs->probability = s->probability;
        ds->n = d->n; ds->time = d->time; ds->flags = d->flags;
        ds->vel = d->velocity; ds->hit = d->hit; ds->acc = d->accent;
        ds->probability = d->probability;
    }
    rings_timing[0] = src->timing[0].length;
    rings_timing[1] = src->timing[0].division;
    rings_timing[2] = src->timing[0].swing;
    rings_timing[3] = src->timing[0].gate;
    drums_timing[0] = src->timing[1].length;
    drums_timing[1] = src->timing[1].division;
    drums_timing[2] = src->timing[1].swing;
    drums_timing[3] = src->timing[1].gate;
    *rings_quantize = src->timing[0].quantize;
    *drums_quantize = src->timing[1].quantize;
}
#endif
