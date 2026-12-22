/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/rings_event_scheduler.h"
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); ++failures; } } while (0)
static void sorted_boundaries(void) {
 ric_rings_event_scheduler_t s; ric_rings_event_scheduler_init(&s,100);
 CHECK(ric_rings_event_schedule(&s,137,RIC_RINGS_STRUM_T1));
 CHECK(ric_rings_event_schedule(&s,111,RIC_RINGS_STRUM_T3));
 CHECK(s.events[0].frame==111 && s.events[1].frame==137);
 CHECK(ric_rings_event_next_chunk(&s,80)==11); CHECK(ric_rings_event_advance(&s,11));
 CHECK(ric_rings_event_take_due(&s)==RIC_RINGS_STRUM_T3);
 CHECK(ric_rings_event_next_chunk(&s,69)==24); CHECK(ric_rings_event_advance(&s,24));
 CHECK(ric_rings_event_next_chunk(&s,45)==2); CHECK(ric_rings_event_advance(&s,2));
 CHECK(ric_rings_event_take_due(&s)==RIC_RINGS_STRUM_T1);
 CHECK(ric_rings_event_next_chunk(&s,43)==24);
}
static void merge_and_boundary(void) {
 ric_rings_event_scheduler_t s; ric_rings_event_scheduler_init(&s,500);
 CHECK(ric_rings_event_schedule(&s,509,RIC_RINGS_STRUM_T1));
 CHECK(ric_rings_event_schedule(&s,509,RIC_RINGS_STRUM_T3)); CHECK(s.count==1);
 CHECK(ric_rings_event_next_chunk(&s,24)==9); CHECK(ric_rings_event_advance(&s,9));
 CHECK(ric_rings_event_take_due(&s)==(RIC_RINGS_STRUM_T1|RIC_RINGS_STRUM_T3));
 CHECK(ric_rings_event_schedule(&s,533,RIC_RINGS_STRUM_T3));
 CHECK(ric_rings_event_next_chunk(&s,24)==24); CHECK(ric_rings_event_advance(&s,24));
 CHECK(ric_rings_event_take_due(&s)==RIC_RINGS_STRUM_T3);
}
static void due_now_and_invalid(void) {
 ric_rings_event_scheduler_t s; ric_rings_event_scheduler_init(&s,0);
 CHECK(ric_rings_event_schedule(&s,0,RIC_RINGS_STRUM_T1));
 CHECK(ric_rings_event_next_chunk(&s,24)==0);
 CHECK(ric_rings_event_take_due(&s)==RIC_RINGS_STRUM_T1);
 CHECK(ric_rings_event_advance(&s,1));
 CHECK(!ric_rings_event_schedule(&s,0,RIC_RINGS_STRUM_T3));
 CHECK(!ric_rings_event_schedule(&s,1,0)); CHECK(!ric_rings_event_schedule(&s,1,4u)); /* Reserved upstream source bits must be translated before this API. */
 CHECK(!ric_rings_event_schedule(&s,1,0x80));
 CHECK(ric_rings_event_next_chunk(&s,100)==24);
}
static void malformed_queue_rejected(void) {
 ric_rings_event_scheduler_t s; ric_rings_event_scheduler_init(&s,10u);
 s.count=RIC_RINGS_EVENT_QUEUE_CAPACITY+1u; CHECK(!ric_rings_event_scheduler_valid(&s));
 CHECK(!ric_rings_event_schedule(&s,11u,RIC_RINGS_STRUM_T1));
 CHECK(ric_rings_event_take_due(&s)==0u && ric_rings_event_next_chunk(&s,24u)==0u);
 ric_rings_event_scheduler_init(&s,10u); s.count=2u;
 s.events[0].frame=12u; s.events[0].source_mask=RIC_RINGS_STRUM_T1;
 s.events[1].frame=11u; s.events[1].source_mask=RIC_RINGS_STRUM_T3;
 CHECK(!ric_rings_event_scheduler_valid(&s));
 ric_rings_event_scheduler_init(&s,10u); s.count=1u; s.events[0].frame=10u; s.events[0].source_mask=0x80u;
 CHECK(!ric_rings_event_scheduler_valid(&s)); CHECK(ric_rings_event_take_due(&s)==0u);
}
static void overflow_and_cursor(void) {
 ric_rings_event_scheduler_t s; uint32_t i; ric_rings_event_scheduler_init(&s,1000);
 CHECK(!ric_rings_event_schedule(&s,999,RIC_RINGS_STRUM_T1));
 for(i=0;i<RIC_RINGS_EVENT_QUEUE_CAPACITY;i++)
  CHECK(ric_rings_event_schedule(&s,1001+i,RIC_RINGS_STRUM_T1));
 CHECK(ric_rings_event_schedule(&s,1001,RIC_RINGS_STRUM_T3));
 CHECK(!ric_rings_event_schedule(&s,2000,RIC_RINGS_STRUM_T3));
 CHECK(s.count==RIC_RINGS_EVENT_QUEUE_CAPACITY);
 CHECK(!ric_rings_event_advance(&s,24)); CHECK(ric_rings_event_next_chunk(&s,24)==1);
 CHECK(ric_rings_event_advance(&s,1));
 CHECK(ric_rings_event_take_due(&s)==(RIC_RINGS_STRUM_T1|RIC_RINGS_STRUM_T3));
 ric_rings_event_scheduler_init(&s,UINT64_MAX-2u); CHECK(!ric_rings_event_advance(&s,3));
}
int main(void) {
 sorted_boundaries(); merge_and_boundary(); due_now_and_invalid(); malformed_queue_rejected(); overflow_and_cursor();
 if (failures) return 1;
 puts("Rings absolute-frame event scheduler: all tests passed");
 return 0;
}
