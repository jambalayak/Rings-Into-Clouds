#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_seq_owner_transition.h"
static void step(ric_rings_seq_owner_state_t *s,uint8_t tr,uint16_t id,
                 const uint8_t *n,uint32_t count,ric_rings_seq_owner_plan_t *p)
{ assert(ric_rings_seq_owner_plan(s,tr,id,n,count,p)==RIC_RINGS_SEQ_OWNER_OK);
  assert(ric_rings_seq_owner_apply(s,tr,id,n,count,p)==RIC_RINGS_SEQ_OWNER_OK); }
int main(void)
{
    ric_rings_seq_owner_state_t s; ric_rings_seq_owner_plan_t p;
    uint8_t a[]={60,64,67}, b[]={64,67,71}, bad[]={64,64};
    ric_rings_seq_owner_state_init(&s);
    step(&s,RIC_RINGS_SEQ_TRANSITION_NOTE,10,a,3,&p);
    assert(p.count==3&&s.owner_id==10&&s.count==3);
    step(&s,RIC_RINGS_SEQ_TRANSITION_SLIDE,10,b,3,&p);
    assert(p.count==4&&p.ops[0].kind==RIC_RINGS_SEQ_OWNER_ON&&p.ops[0].note==64);
    assert(p.ops[1].kind==RIC_RINGS_SEQ_OWNER_ON&&p.ops[1].note==67);
    assert(p.ops[2].kind==RIC_RINGS_SEQ_OWNER_ON&&p.ops[2].note==71);
    assert(p.ops[3].kind==RIC_RINGS_SEQ_OWNER_OFF&&p.ops[3].note==60&&p.ops[3].owner_id==10);
    step(&s,RIC_RINGS_SEQ_TRANSITION_TIE,0,0,0,&p);
    assert(!p.count&&s.owner_id==10&&s.count==3);
    step(&s,RIC_RINGS_SEQ_TRANSITION_RATCHET,10,b,3,&p);
    assert(p.count==6&&p.ops[0].kind==RIC_RINGS_SEQ_OWNER_OFF&&p.ops[0].owner_id==10);
    assert(p.ops[3].kind==RIC_RINGS_SEQ_OWNER_ON&&p.ops[3].owner_id==10&&s.owner_id==10);
    { ric_rings_seq_owner_state_t before=s;
      assert(ric_rings_seq_owner_plan(&s,RIC_RINGS_SEQ_TRANSITION_SLIDE,11,b,3,&p)==RIC_RINGS_SEQ_OWNER_INVALID);
      assert(ric_rings_seq_owner_plan(&s,RIC_RINGS_SEQ_TRANSITION_RATCHET,11,b,3,&p)==RIC_RINGS_SEQ_OWNER_INVALID);
      assert(ric_rings_seq_owner_plan(&s,RIC_RINGS_SEQ_TRANSITION_SLIDE,10,bad,2,&p)==RIC_RINGS_SEQ_OWNER_INVALID);
      assert(s.owner_id==before.owner_id&&s.count==before.count&&s.notes[0]==before.notes[0]); }
    /* A forged ratchet plan with a different ON owner must fail atomically. */
    assert(ric_rings_seq_owner_plan(&s,RIC_RINGS_SEQ_TRANSITION_RATCHET,10,b,3,&p)==RIC_RINGS_SEQ_OWNER_OK);
    p.ops[3].owner_id=11;
    { ric_rings_seq_owner_state_t before=s;
      assert(ric_rings_seq_owner_apply(&s,RIC_RINGS_SEQ_TRANSITION_RATCHET,10,b,3,&p)==RIC_RINGS_SEQ_OWNER_INVALID);
      assert(s.owner_id==before.owner_id&&s.count==before.count&&s.notes[0]==before.notes[0]); }
    step(&s,RIC_RINGS_SEQ_TRANSITION_RELEASE,0,0,0,&p);
    assert(p.count==3&&s.owner_id==0&&s.count==0);
    assert(ric_rings_seq_owner_plan(&s,RIC_RINGS_SEQ_TRANSITION_SLIDE,1,a,3,&p)==RIC_RINGS_SEQ_OWNER_INVALID);
    puts("Rings sequencer owner transition tests passed"); return 0;
}
