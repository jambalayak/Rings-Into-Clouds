#include <assert.h>
#include <stdint.h>
#include "rings_seq_segment_walker.h"
static void expect(const ric_seq_walk_result_t*r,uint32_t i,uint32_t at,uint32_t kind,uint32_t step){assert(i<r->count);assert(r->events[i].sample_offset==at);assert(r->events[i].kind==kind);assert(r->events[i].step_index==step);}
int main(void){
 ric_seq_walk_result_t r;
 const ric_seq_walk_step_t one[]={{100u,30u,80u}};
 assert(ric_seq_segment_walk(one,1u,0u,100u,RIC_SEQ_WALK_NO_GATE,&r));assert(r.count==2u);expect(&r,0u,30u,RIC_SEQ_WALK_NUDGE_LATE,0u);expect(&r,1u,80u,RIC_SEQ_WALK_NUDGE_EARLY,1u);
 {const ric_seq_walk_step_t z[]={{64u,0u,0u}};assert(ric_seq_segment_walk(z,1u,0u,32u,0u,&r));assert(r.count==3u);expect(&r,0u,0u,RIC_SEQ_WALK_GATE_RELEASE,0u);expect(&r,1u,0u,RIC_SEQ_WALK_NUDGE_LATE,0u);expect(&r,2u,0u,RIC_SEQ_WALK_NUDGE_EARLY,1u);}
 {const ric_seq_walk_step_t x[]={{20u,20u,RIC_SEQ_WALK_NONE},{30u,0u,RIC_SEQ_WALK_NONE}};assert(ric_seq_segment_walk(x,2u,10u,25u,RIC_SEQ_WALK_NO_GATE,&r));assert(r.count==3u);expect(&r,0u,10u,RIC_SEQ_WALK_NUDGE_LATE,0u);expect(&r,1u,10u,RIC_SEQ_WALK_STEP_BOUNDARY,0u);expect(&r,2u,10u,RIC_SEQ_WALK_NUDGE_LATE,1u);}
 {const ric_seq_walk_step_t x[]={{20u,RIC_SEQ_WALK_NONE,15u},{30u,RIC_SEQ_WALK_NONE,RIC_SEQ_WALK_NONE}};assert(ric_seq_segment_walk(x,2u,0u,18u,RIC_SEQ_WALK_NO_GATE,&r));assert(r.count==1u);expect(&r,0u,15u,RIC_SEQ_WALK_NUDGE_EARLY,1u);}
 {const ric_seq_walk_step_t x[]={{80u,5u,RIC_SEQ_WALK_NONE}};assert(ric_seq_segment_walk(x,1u,12u,16u,16u,&r));assert(r.count==1u);expect(&r,0u,0u,RIC_SEQ_WALK_NUDGE_LATE,0u);}
 {const ric_seq_walk_step_t x[]={{20u,RIC_SEQ_WALK_NONE,RIC_SEQ_WALK_NONE},{30u,0u,RIC_SEQ_WALK_NONE}};assert(ric_seq_segment_walk(x,2u,10u,25u,7u,&r));assert(r.count==3u);expect(&r,0u,7u,RIC_SEQ_WALK_GATE_RELEASE,0u);expect(&r,1u,10u,RIC_SEQ_WALK_STEP_BOUNDARY,0u);expect(&r,2u,10u,RIC_SEQ_WALK_NUDGE_LATE,1u);}
 {uint32_t at=99u;const ric_seq_walk_step_t x[]={{100u,25u,RIC_SEQ_WALK_NONE}};assert(ric_seq_segment_walk(x,1u,0u,90u,RIC_SEQ_WALK_NO_GATE,&r));assert(ric_seq_ratchet_due_offset(100u,0u,90u,4u,3u,0u,90u,&at));assert(at==25u);assert(ric_seq_walk_add_final_ratchet(&r,100u,0u,90u,4u,3u,0u,90u,0u,1u));assert(r.count==2u);expect(&r,0u,25u,RIC_SEQ_WALK_NUDGE_LATE,0u);expect(&r,1u,25u,RIC_SEQ_WALK_RATCHET,0u);assert(ric_seq_ratchet_due_offset(100u,30u,80u,4u,3u,12u,62u,&at));assert(at==12u);assert(ric_seq_ratchet_due_offset(100u,30u,80u,4u,2u,12u,62u,&at));assert(at==32u);assert(!ric_seq_ratchet_due_offset(100u,0u,90u,4u,0u,0u,100u,&at));assert(!ric_seq_ratchet_due_offset(100u,0u,25u,4u,3u,0u,25u,&at));}
 {const ric_seq_walk_step_t bad[]={{8u,0u,0u}};assert(!ric_seq_segment_walk(bad,1u,8u,4u,RIC_SEQ_WALK_NO_GATE,&r));assert(!r.count);assert(!ric_seq_segment_walk(bad,1u,0u,0u,RIC_SEQ_WALK_NO_GATE,&r));assert(!ric_seq_segment_walk(bad,1u,0u,16u,RIC_SEQ_WALK_NO_GATE,&r));assert(!r.count&&r.overflow);}
 return 0;
}