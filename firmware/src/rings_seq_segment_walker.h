#ifndef RIC_RINGS_SEQ_SEGMENT_WALKER_H
#define RIC_RINGS_SEQ_SEGMENT_WALKER_H
#include <stdint.h>
#include "rings_midi_grid_timeline.h"
#define RIC_SEQ_WALK_MAX_STEPS 16u
#define RIC_SEQ_WALK_MAX_EVENTS 64u
#define RIC_SEQ_WALK_NONE 0xFFFFu
#define RIC_SEQ_WALK_NO_GATE UINT32_MAX
enum { RIC_SEQ_WALK_GATE_RELEASE=0u, RIC_SEQ_WALK_NUDGE_LATE=1u, RIC_SEQ_WALK_NUDGE_EARLY=2u, RIC_SEQ_WALK_STEP_BOUNDARY=3u, RIC_SEQ_WALK_RATCHET=4u };
/* ratchet_next is the next 1-based repeat ordinal (0 means the first repeat);
 * ratchet_hits is 2..4 for ratcheted steps, or 0/1 for ordinary steps. */
typedef struct { uint16_t length, late_offset, early_offset; uint8_t step_index, next_step_index, ratchet_hits, ratchet_next; } ric_seq_walk_step_t;
typedef struct { uint16_t sample_offset; uint8_t kind, step_index, ordinal; } ric_seq_walk_event_t;
typedef struct { ric_seq_walk_event_t events[RIC_SEQ_WALK_MAX_EVENTS]; uint8_t count, overflow; } ric_seq_walk_result_t;
static inline void ric_seq_walk_clear(ric_seq_walk_result_t *out) { if(out){out->count=0u;out->overflow=0u;} }
static inline int ric_seq_walk_push(ric_seq_walk_result_t *out,uint32_t offset,uint32_t block_samples,uint8_t kind,uint8_t step_index,uint8_t ordinal)
{
 uint32_t at; ric_seq_walk_event_t e;
 if(!out||out->overflow||!block_samples||block_samples>65535u||offset>=block_samples||kind>RIC_SEQ_WALK_RATCHET)return 0;
 if(out->count>=RIC_SEQ_WALK_MAX_EVENTS){out->count=0u;out->overflow=1u;return 0;}
 e.sample_offset=(uint16_t)offset;e.kind=kind;e.step_index=step_index;e.ordinal=ordinal;at=out->count;
 while(at){const ric_seq_walk_event_t *p=&out->events[at-1u];
  if(p->sample_offset<e.sample_offset||(p->sample_offset==e.sample_offset&&(p->kind==RIC_SEQ_WALK_GATE_RELEASE||e.kind!=RIC_SEQ_WALK_GATE_RELEASE)))break;
  out->events[at]=*p;--at;
 }
 out->events[at]=e;++out->count;return 1;
}
/* Append every ratchet threshold crossed in this step segment. The caller
 * carries ratchet_next across segments, so a threshold deferred at a block
 * edge is emitted at offset zero in the next segment. Step-end thresholds are
 * excluded: the boundary belongs to the following step. */
static inline int ric_seq_walk_step_ratchets(
    ric_seq_walk_result_t *out, const ric_seq_walk_step_t *step,
    uint32_t phase, uint32_t elapsed, uint32_t segment,
    uint32_t block_samples)
{
    uint32_t hits, ordinal, first, end_phase;
    if (!out || !step) return 0;
    hits = step->ratchet_hits;
    if (hits > 4u) return 0;
    if (hits <= 1u) return step->ratchet_next == 0u;
    if (!step->length || phase >= step->length ||
        segment > step->length - phase)
        return 0;
    first = step->ratchet_next ? step->ratchet_next : 1u;
    if (first > hits) return 0;
    if (first == hits) return 1;
    end_phase = phase + segment;
    for (ordinal = first; ordinal < hits; ++ordinal) {
        uint32_t threshold = ordinal * (step->length / hits);
        uint32_t relative;
        if (threshold > end_phase || (threshold == end_phase && threshold > phase)) break;
        relative = threshold <= phase ? 0u : threshold - phase;
        if (elapsed + relative >= block_samples) break;
        if (!ric_seq_walk_push(out, elapsed + relative, block_samples,
                RIC_SEQ_WALK_RATCHET, step->step_index, (uint8_t)ordinal))
            return 0;
    }
    return 1;
}

/* Pure internal-clock planner. Caller supplies swung lengths and already-latched
 * NUDGE/TIME thresholds. It never rolls chance, changes tie/slide state, reads
 * patterns, or consumes external MIDI-grid units. A threshold at/past a step
 * end clamps to that boundary; a boundary at block end is deferred. */
static inline int ric_seq_segment_walk(const ric_seq_walk_step_t *steps,uint32_t step_count,uint32_t phase_in_step,uint32_t block_samples,uint32_t gate_remaining,ric_seq_walk_result_t *out)
{
 uint32_t step,elapsed=0u,phase;
 if(!out)return 0;
 ric_seq_walk_clear(out);
 if(!steps||!step_count||step_count>RIC_SEQ_WALK_MAX_STEPS||!block_samples||block_samples>65535u||!steps[0].length||phase_in_step>=steps[0].length)return 0;
 if(gate_remaining!=RIC_SEQ_WALK_NO_GATE&&gate_remaining<block_samples&&!ric_seq_walk_push(out,gate_remaining,block_samples,RIC_SEQ_WALK_GATE_RELEASE,0u,0u))goto invalid;
 phase=phase_in_step;
 for(step=0u;elapsed<block_samples&&step<step_count;++step){
  uint32_t length=steps[step].length,segment,end,threshold;
  if(!length||phase>=length)goto invalid;
  segment=length-phase;
  end=elapsed+segment;
  if(end<elapsed)goto invalid;
  threshold=steps[step].late_offset;
  if(threshold!=RIC_SEQ_WALK_NONE){uint32_t rel=threshold<=phase?0u:threshold>=length?segment:threshold-phase;if(elapsed+rel<block_samples&&!ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_NUDGE_LATE,steps[step].step_index,0u))goto invalid;}
  threshold=steps[step].early_offset;
  if(threshold!=RIC_SEQ_WALK_NONE){uint32_t rel=threshold<=phase?0u:threshold>=length?segment:threshold-phase;if(elapsed+rel<block_samples&&!ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_NUDGE_EARLY,steps[step].next_step_index,0u))goto invalid;}
  if(!ric_seq_walk_step_ratchets(out,&steps[step],phase,elapsed,segment,block_samples))goto invalid;
  if(end<block_samples){if(!ric_seq_walk_push(out,end,block_samples,RIC_SEQ_WALK_STEP_BOUNDARY,steps[step].step_index,0u))goto invalid;elapsed=end;phase=0u;}else elapsed=block_samples;
  
 }
 if(elapsed<block_samples)goto invalid;
 return 1;
invalid: ric_seq_walk_clear(out);out->overflow=1u;return 0;
}

/* Map the phase-domain walk through one captured external MIDI-clock
 * segment. Phase thresholds are resolved with the same fractional carry used
 * to advance the track; physical offsets remain block-relative. */
static inline int ric_seq_segment_walk_external(
    const ric_seq_walk_step_t *steps, uint32_t step_count,
    uint32_t phase_in_step, const ric_midi_grid_segment_t *segment,
    uint32_t gate_remaining, ric_seq_walk_result_t *out)
{
    ric_seq_walk_result_t phase_walk;
    uint32_t i, physical;
    if (!out || !segment || !segment->block_samples ||
        segment->block_samples > 65535u ||
        segment->sample_before >= segment->block_samples ||
        segment->sample_after < segment->sample_before ||
        segment->sample_after > segment->block_samples) {
        if (out) { ric_seq_walk_clear(out); out->overflow = 1u; }
        return 0;
    }
    ric_seq_walk_clear(out);
    if (!segment->phase_advance) {
        if (!steps || !step_count || step_count > RIC_SEQ_WALK_MAX_STEPS ||
            !steps[0].length) {
            out->overflow = 1u;
            return 0;
        }
        if (gate_remaining == 0u &&
            !ric_seq_walk_push(out, segment->sample_before,
                segment->block_samples, RIC_SEQ_WALK_GATE_RELEASE, 0u, 0u))
            return 0;
        if (steps[0].late_offset != RIC_SEQ_WALK_NONE &&
            (steps[0].late_offset <= phase_in_step ||
             phase_in_step >= steps[0].length) &&
            !ric_seq_walk_push(out, segment->sample_before,
                segment->block_samples, RIC_SEQ_WALK_NUDGE_LATE,
                steps[0].step_index, 0u))
            return 0;
        if (steps[0].early_offset != RIC_SEQ_WALK_NONE &&
            steps[0].early_offset <= phase_in_step &&
            !ric_seq_walk_push(out, segment->sample_before,
                segment->block_samples, RIC_SEQ_WALK_NUDGE_EARLY,
                steps[0].next_step_index, 0u))
            return 0;
        if (phase_in_step < steps[0].length &&
            !ric_seq_walk_step_ratchets(out, &steps[0], phase_in_step,
                segment->sample_before, 0u, segment->block_samples))
            return 0;
        if (phase_in_step >= steps[0].length &&
            !ric_seq_walk_push(out, segment->sample_before,
                segment->block_samples, RIC_SEQ_WALK_STEP_BOUNDARY,
                steps[0].step_index, 0u))
            return 0;
        return 1;
    }
    if (!ric_seq_segment_walk(steps, step_count, phase_in_step,
            segment->phase_advance, gate_remaining, &phase_walk)) {
        out->overflow = phase_walk.overflow;
        return 0;
    }
    for (i = 0u; i < phase_walk.count; ++i) {
        if (!ric_midi_grid_segment_threshold_offset(segment,
                phase_walk.events[i].sample_offset, &physical) ||
            !ric_seq_walk_push(out, physical, segment->block_samples,
                phase_walk.events[i].kind, phase_walk.events[i].step_index,
                phase_walk.events[i].ordinal)) {
            ric_seq_walk_clear(out);
            out->overflow = 1u;
            return 0;
        }
    }
    return 1;
}

/* seq_ratchet is evaluated once after seq_tick's complete boundary loop.
 * This helper therefore reports at most one repeat for the final active
 * step in a block, never every threshold crossed by earlier steps. */
static inline int ric_seq_ratchet_due_offset(
    uint32_t step_length, uint32_t phase_before, uint32_t phase_after,
    uint32_t hits, uint32_t ratchets_remaining, uint32_t block_elapsed,
    uint32_t block_samples, uint32_t *sample_offset)
{
    uint32_t threshold, relative, absolute;
    if (!step_length || phase_after < phase_before ||
        phase_after >= step_length || hits < 2u || hits > 4u ||
        !ratchets_remaining || ratchets_remaining >= hits ||
        !block_samples || block_samples > 65535u ||
        block_elapsed >= block_samples ||
        phase_after - phase_before != block_samples - block_elapsed ||
        !sample_offset)
        return 0;
    threshold = (hits - ratchets_remaining) * (step_length / hits);
    if (phase_after < threshold)
        return 0;
    relative = threshold <= phase_before ? 0u : threshold - phase_before;
    absolute = block_elapsed + relative;
    if (absolute >= block_samples)
        return 0;
    *sample_offset = absolute;
    return 1;
}

static inline int ric_seq_walk_add_final_ratchet(
    ric_seq_walk_result_t *out, uint32_t step_length,
    uint32_t phase_before, uint32_t phase_after,
    uint32_t hits, uint32_t ratchets_remaining,
    uint32_t block_elapsed, uint32_t block_samples,
    uint8_t step_index, uint8_t ordinal)
{
    uint32_t offset;
    if (!ric_seq_ratchet_due_offset(step_length, phase_before, phase_after,
            hits, ratchets_remaining, block_elapsed, block_samples, &offset))
        return 0;
    return ric_seq_walk_push(out, offset, block_samples,
        RIC_SEQ_WALK_RATCHET, step_index, ordinal);
}

#endif
