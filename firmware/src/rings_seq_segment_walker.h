#ifndef RIC_RINGS_SEQ_SEGMENT_WALKER_H
#define RIC_RINGS_SEQ_SEGMENT_WALKER_H
#include <stdint.h>
#include "rings_seq_sample_offset.h"
#define RIC_SEQ_WALK_MAX_STEPS 16u
#define RIC_SEQ_WALK_MAX_EVENTS 128u
#define RIC_SEQ_WALK_NONE 0xFFFFu
#define RIC_SEQ_WALK_NO_GATE UINT32_MAX
enum { RIC_SEQ_WALK_GATE_RELEASE=0u, RIC_SEQ_WALK_NUDGE_LATE=1u, RIC_SEQ_WALK_NUDGE_EARLY=2u, RIC_SEQ_WALK_STEP_BOUNDARY=3u, RIC_SEQ_WALK_RATCHET=4u };
typedef struct { uint16_t length, late_offset, early_offset; uint8_t step_index, next_step_index; uint8_t ratchet_hits, ratchet_first; } ric_seq_walk_step_t;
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
  if(p->sample_offset<e.sample_offset||
     (p->sample_offset==e.sample_offset&&
      (p->kind==RIC_SEQ_WALK_GATE_RELEASE||e.kind!=RIC_SEQ_WALK_GATE_RELEASE)))break;
  out->events[at]=*p;--at;
 }
 out->events[at]=e;++out->count;return 1;
}
/* Add a gate belonging to a note that starts inside this block. The
 * countdown begins at onset_offset, not at block entry. A valid gate that
 * expires at/past block end is carried by remaining_after and emits no event.
 * Gate releases retain the walker's same-sample priority. */
static inline int ric_seq_walk_add_gate_after_onset(
    ric_seq_walk_result_t *out, uint32_t onset_offset,
    uint32_t gate_samples, uint32_t block_samples,
    uint8_t step_index, uint32_t *remaining_after)
{
    uint32_t offset = 0u, remaining = 0u;
    if (!out || !remaining_after || !block_samples ||
        block_samples > 65535u || onset_offset >= block_samples ||
        gate_samples > UINT32_MAX - onset_offset)
        return 0;
    if (ric_seq_internal_gate_after_onset(onset_offset, gate_samples,
            block_samples, &offset, &remaining)) {
        if (!ric_seq_walk_push(out, offset, block_samples,
                RIC_SEQ_WALK_GATE_RELEASE, step_index, 0u))
            return 0;
    } else {
        uint32_t expiry = onset_offset + gate_samples;
        if (expiry < block_samples)
            return 0;
        remaining = expiry - block_samples;
    }
    *remaining_after = remaining;
    return 1;
}

/* Pure internal-clock planner. Caller supplies swung lengths and already-latched
 * NUDGE/TIME thresholds. It never rolls chance, changes tie/slide state, reads
 * patterns, or consumes external MIDI-grid units. A threshold at/past a step
 * end clamps to that boundary; a boundary at block end is deferred. */
static inline int ric_seq_segment_walk(const ric_seq_walk_step_t *steps,uint32_t step_count,uint32_t phase_in_step,uint32_t block_samples,uint32_t gate_remaining,ric_seq_walk_result_t *out)
{
 uint32_t step,elapsed=0u,phase;
 if(!out) return 0;
 ric_seq_walk_clear(out);
 if(!steps||!step_count||step_count>RIC_SEQ_WALK_MAX_STEPS||!block_samples||block_samples>65535u||!steps[0].length||phase_in_step>=steps[0].length)return 0;
 for(step=0u;step<step_count;++step){
  uint32_t hits=steps[step].ratchet_hits,first=steps[step].ratchet_first;
  if(hits>4u||(hits>=2u&&(!first||first>=hits))||(hits<2u&&first))goto invalid;
 }
 if(gate_remaining!=RIC_SEQ_WALK_NO_GATE&&gate_remaining<block_samples&&!ric_seq_walk_push(out,gate_remaining,block_samples,RIC_SEQ_WALK_GATE_RELEASE,0u,0u))goto invalid;
 phase=phase_in_step;
 for(step=0u;elapsed<block_samples&&step<step_count;++step){
  uint32_t length=steps[step].length,segment,end,threshold;
  if(!length||phase>=length) goto invalid;
  segment=length-phase;
  end=elapsed+segment;
  if(end<elapsed) goto invalid;
  threshold=steps[step].late_offset;
  if(threshold!=RIC_SEQ_WALK_NONE){uint32_t rel=threshold<=phase?0u:threshold>=length?segment:threshold-phase;if(elapsed+rel<block_samples&&!ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_NUDGE_LATE,steps[step].step_index,0u))goto invalid;}
  threshold=steps[step].early_offset;
  if(threshold!=RIC_SEQ_WALK_NONE){uint32_t rel=threshold<=phase?0u:threshold>=length?segment:threshold-phase;if(elapsed+rel<block_samples&&!ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_NUDGE_EARLY,steps[step].next_step_index,0u))goto invalid;}
  /* Emit every remaining ratchet threshold for every crossed step, not
   * merely the final step. Thresholds are step-local and the segment end is
   * exclusive, matching the sequencer's block-end deferral rule. */
  if(steps[step].ratchet_hits>=2u){
   uint32_t hits=steps[step].ratchet_hits,ordinal;
   for(ordinal=steps[step].ratchet_first;ordinal<hits;++ordinal){
    uint32_t at=ordinal*(length/hits);
    if(at>=phase){
     uint32_t rel=at-phase;
     if(rel<segment&&elapsed+rel<block_samples&&
        !ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_RATCHET,
                           steps[step].step_index,(uint8_t)ordinal))goto invalid;
    }
   }
  }
  if(end<block_samples){if(!ric_seq_walk_push(out,end,block_samples,RIC_SEQ_WALK_STEP_BOUNDARY,steps[step].step_index,0u))goto invalid;elapsed=end;phase=0u;}else elapsed=block_samples;
  
 }
 if(elapsed<block_samples)goto invalid;
 return 1;
invalid: ric_seq_walk_clear(out);out->overflow=1u;return 0;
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
