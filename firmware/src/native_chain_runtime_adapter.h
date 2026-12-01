/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native song source -> frozen four-track runtime pattern adapter.
 * This is deliberately separate from slot loading and publication.
 */
#ifndef RIC_NATIVE_CHAIN_RUNTIME_ADAPTER_H
#define RIC_NATIVE_CHAIN_RUNTIME_ADAPTER_H
#include <stdint.h>
#include "core.h"
#include "native_chain_source_store.h"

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
    if (!src || !check_motion ||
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
    src->motion = staged;
    return 1;
}

/* Validate every distinct referenced source before the caller writes any
 * live playback cache. loaded_mask must exactly match the arrangement's
 * non-silent A-D references; partial staging is disposable on failure. */
static inline int ric_native_chain_sources_preflight(
    const ric_song_chain_state_t *song,
    ric_native_chain_source_t staged[4], uint8_t loaded_mask,
    ric_native_chain_motion_check_fn check_motion, void *context)
{
    uint8_t needed = 0u;
    unsigned row, slot;
    if (!song || !staged || !check_motion ||
        !ric_song_chain_valid(song) || !song->count)
        return 0;
    for (row = 0; row < song->count; ++row) {
        if (song->row[row].rings_slot < RIC_SONG_CHAIN_SILENT)
            needed |= (uint8_t)(1u << song->row[row].rings_slot);
        if (song->row[row].drums_slot < RIC_SONG_CHAIN_SILENT)
            needed |= (uint8_t)(1u << song->row[row].drums_slot);
    }
    if (needed != loaded_mask)
        return 0;
    for (slot = 0; slot < 4u; ++slot)
        if ((needed & (uint8_t)(1u << slot)) &&
            !ric_native_chain_source_preflight(&staged[slot], check_motion, context))
            return 0;
    return 1;
}

/* Convert the validated native two-lane arrangement to the frozen runtime
 * row type. Stage locally so invalid arrangements leave caller output intact. */
static inline int ric_native_chain_song_to_runtime(
    const ric_song_chain_state_t *song, uint8_t *count_out,
    chain_live_row_t rows_out[RIC_SONG_CHAIN_ROWS])
{
    chain_live_row_t staged[RIC_SONG_CHAIN_ROWS];
    unsigned i;
    if (!song || !count_out || !rows_out ||
        !ric_song_chain_valid(song) || !song->count)
        return 0;
    for (i = 0; i < song->count; ++i) {
        staged[i].slot[0] = song->row[i].rings_slot;
        staged[i].slot[1] = song->row[i].drums_slot;
        staged[i].repeat = song->row[i].repeat;
    }
    *count_out = song->count;
    for (i = 0; i < song->count; ++i)
        rows_out[i] = staged[i];
    for (; i < RIC_SONG_CHAIN_ROWS; ++i) {
        rows_out[i].slot[0] = RIC_SONG_CHAIN_SILENT;
        rows_out[i].slot[1] = RIC_SONG_CHAIN_SILENT;
        rows_out[i].repeat = 1u;
    }
    return 1;
}

/* Complete non-publishing preparation boundary: load each distinct slot,
 * preflight every source, and stage the two-lane runtime arrangement. Caller
 * output is written only after every load and validation has succeeded. */
static inline int ric_native_chain_sources_prepare(
    const ric_song_chain_state_t *song,
    ric_native_chain_source_t staged[4],
    ric_project_bundle_state_t *bundle,
    uint8_t *encoded, size_t encoded_capacity,
    ric_native_chain_slot_read_fn read_slot, void *read_context,
    ric_native_chain_motion_check_fn check_motion, void *motion_context,
    uint8_t *count_out, chain_live_row_t rows_out[RIC_SONG_CHAIN_ROWS],
    uint8_t *loaded_mask_out)
{
    chain_live_row_t rows[RIC_SONG_CHAIN_ROWS];
    uint8_t count, loaded;
    unsigned i;
    if (!count_out || !rows_out || !loaded_mask_out ||
        !ric_native_chain_sources_load(song, staged, bundle, encoded,
                                       encoded_capacity, read_slot,
                                       read_context, &loaded) ||
        !ric_native_chain_sources_preflight(song, staged, loaded,
                                            check_motion, motion_context) ||
        !ric_native_chain_song_to_runtime(song, &count, rows))
        return 0;
    *count_out = count;
    *loaded_mask_out = loaded;
    for (i = 0; i < RIC_SONG_CHAIN_ROWS; ++i)
        rows_out[i] = rows[i];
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
