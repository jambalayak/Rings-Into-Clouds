#ifndef RIC_RINGS_SEQ_SEGMENT_WALKER_H
#define RIC_RINGS_SEQ_SEGMENT_WALKER_H
#include <stdint.h>
#define RIC_SEQ_WALK_MAX_STEPS 16u
#define RIC_SEQ_WALK_MAX_EVENTS 64u
#define RIC_SEQ_WALK_NONE 0xFFFFu
#define RIC_SEQ_WALK_NO_GATE UINT32_MAX
enum { RIC_SEQ_WALK_GATE_RELEASE=0u, RIC_SEQ_WALK_NUDGE_LATE=1u, RIC_SEQ_WALK_NUDGE_EARLY=2u, RIC_SEQ_WALK_STEP_BOUNDARY=3u, RIC_SEQ_WALK_RATCHET=4u };
typedef struct { uint16_t length, late_offset, early_offset; uint8_t ratchets; } ric_seq_walk_step_t;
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
/* Pure internal-clock planner. Caller supplies swung lengths and already-latched
 * NUDGE/TIME thresholds. It never rolls chance, changes tie/slide state, reads
 * patterns, or consumes external MIDI-grid units. A threshold at/past a step
 * end clamps to that boundary; a boundary at block end is deferred. */
static inline int ric_seq_segment_walk(const ric_seq_walk_step_t *steps,uint32_t step_count,uint32_t phase_in_step,uint32_t block_samples,uint32_t gate_remaining,ric_seq_walk_result_t *out)
{
 uint32_t step,elapsed=0u,phase,ratchet_offsets[RIC_SEQ_WALK_MAX_STEPS][3];uint8_t ratchet_counts[RIC_SEQ_WALK_MAX_STEPS]={0u},walked=0u;
 if(!out)return 0;ric_seq_walk_clear(out);
 if(!steps||!step_count||step_count>RIC_SEQ_WALK_MAX_STEPS||!block_samples||block_samples>65535u||!steps[0].length||phase_in_step>=steps[0].length)return 0;
 if(gate_remaining!=RIC_SEQ_WALK_NO_GATE&&gate_remaining<block_samples&&!ric_seq_walk_push(out,gate_remaining,block_samples,RIC_SEQ_WALK_GATE_RELEASE,0u,0u))goto invalid;
 phase=phase_in_step;
 for(step=0u;elapsed<block_samples&&step<step_count;++step){
  uint32_t length=steps[step].length,segment,end,threshold,hits,k;
  if(!length||phase>=length)goto invalid;segment=length-phase;end=elapsed+segment;if(end<elapsed)goto invalid;
  threshold=steps[step].late_offset;
  if(threshold!=RIC_SEQ_WALK_NONE){uint32_t rel=threshold<=phase?0u:threshold>=length?segment:threshold-phase;if(elapsed+rel<block_samples&&!ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_NUDGE_LATE,(uint8_t)step,0u))goto invalid;}
  threshold=steps[step].early_offset;
  if(threshold!=RIC_SEQ_WALK_NONE){uint32_t rel=threshold<=phase?0u:threshold>=length?segment:threshold-phase;if(elapsed+rel<block_samples&&!ric_seq_walk_push(out,elapsed+rel,block_samples,RIC_SEQ_WALK_NUDGE_EARLY,(uint8_t)step,0u))goto invalid;}
  hits=steps[step].ratchets;if(!hits)hits=1u;if(hits>4u)goto invalid;
  ratchet_counts[step]=(uint8_t)(hits-1u);for(k=1u;k<hits;++k)ratchet_offsets[step][k-1u]=k*(length/hits);
  if(end<block_samples){if(!ric_seq_walk_push(out,end,block_samples,RIC_SEQ_WALK_STEP_BOUNDARY,(uint8_t)step,0u))goto invalid;elapsed=end;phase=0u;}else elapsed=block_samples;
  ++walked;
 }
 if(elapsed<block_samples)goto invalid;
 /* Add ratchets after the complete boundary walk. Their exact offsets are
  * still sorted, and a boundary wins a same-sample tie. */
 for(step=0u;step<walked;++step){uint32_t k;
  for(k=0u;k<ratchet_counts[step];++k){uint32_t absolute,j;
   if(!step)absolute=ratchet_offsets[step][k]>phase_in_step?ratchet_offsets[step][k]-phase_in_step:0u;
   else{absolute=steps[0].length-phase_in_step;for(j=1u;j<step;++j)absolute+=steps[j].length;absolute+=ratchet_offsets[step][k];}
   if(absolute<block_samples&&!ric_seq_walk_push(out,absolute,block_samples,RIC_SEQ_WALK_RATCHET,(uint8_t)step,(uint8_t)(k+1u)))goto invalid;
  }
 }
 return 1;
invalid: ric_seq_walk_clear(out);out->overflow=1u;return 0;
}
#endif
