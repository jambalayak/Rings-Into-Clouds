/* SPDX-License-Identifier: GPL-3.0-only
 * Host-testable sequencer owner transition planner.
 */
#ifndef RIC_RINGS_SEQ_OWNER_TRANSITION_H
#define RIC_RINGS_SEQ_OWNER_TRANSITION_H
#include <stdint.h>
#define RIC_RINGS_SEQ_OWNER_MAX_NOTES 4u
#define RIC_RINGS_SEQ_OWNER_MAX_OPS 8u
enum { RIC_RINGS_SEQ_TRANSITION_NOTE, RIC_RINGS_SEQ_TRANSITION_SLIDE,
       RIC_RINGS_SEQ_TRANSITION_TIE, RIC_RINGS_SEQ_TRANSITION_RELEASE,
       RIC_RINGS_SEQ_TRANSITION_RATCHET };
enum { RIC_RINGS_SEQ_OWNER_OFF = 1u, RIC_RINGS_SEQ_OWNER_ON = 2u,
       RIC_RINGS_SEQ_OWNER_RETRIGGER = 3u, RIC_RINGS_SEQ_OWNER_PITCH = 4u,
       RIC_RINGS_SEQ_OWNER_CHORD_SLIDE = 5u };
enum { RIC_RINGS_SEQ_OWNER_OK, RIC_RINGS_SEQ_OWNER_INVALID };
typedef struct { uint16_t owner_id; uint8_t count, notes[4]; } ric_rings_seq_owner_state_t;
typedef struct { uint16_t owner_id; uint8_t kind, note; } ric_rings_seq_owner_op_t;
typedef struct { uint8_t count; ric_rings_seq_owner_op_t ops[8]; } ric_rings_seq_owner_plan_t;
static inline int ric_rings_seq_owner_notes_valid(const uint8_t *n, uint32_t c)
{
    uint32_t i,j;
    if (c > 4u || (c && !n)) return 0;
    for (i=0;i<c;i++) { if (n[i]>127u) return 0; for(j=0;j<i;j++) if(n[i]==n[j]) return 0; }
    return 1;
}
static inline void ric_rings_seq_owner_state_init(ric_rings_seq_owner_state_t *s)
{ if(s){s->owner_id=0u;s->count=0u;} }
/* A slide is one complete destination group, never duplicate owner NOTE_ON
 * plus partial NOTE_OFF. Same pitch sets are silent (including reordered
 * chords); a singleton retune is PITCH. NOTE releases before fresh onset,
 * RATCHET retriggers, TIE emits nothing, RELEASE releases the saved group. */
static inline int ric_rings_seq_owner_same_set(const ric_rings_seq_owner_state_t *s,
    const uint8_t *notes, uint32_t n)
{
    uint32_t i,j;
    if (s->count != n) return 0;
    for (i=0u;i<n;++i) {
        for (j=0u;j<n && notes[i]!=s->notes[j];++j) {}
        if (j==n) return 0;
    }
    return 1;
}
static inline uint8_t ric_rings_seq_owner_plan(const ric_rings_seq_owner_state_t *s,
    uint8_t tr, uint16_t next_id, const uint8_t *notes, uint32_t n,
    ric_rings_seq_owner_plan_t *p)
{
    uint32_t i; uint8_t old_n; uint16_t old_id;
    if(!s||!p||s->count>4u||!ric_rings_seq_owner_notes_valid(s->notes,s->count)||
       ((s->count==0u)!=(s->owner_id==0u))) return RIC_RINGS_SEQ_OWNER_INVALID;
    p->count=0u; old_n=s->count; old_id=s->owner_id;
    if(tr==RIC_RINGS_SEQ_TRANSITION_TIE)
        return (!n&&!notes&&!next_id)?RIC_RINGS_SEQ_OWNER_OK:RIC_RINGS_SEQ_OWNER_INVALID;
    if(tr==RIC_RINGS_SEQ_TRANSITION_RELEASE) {
        if(n||notes||next_id) return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<old_n;i++){p->ops[p->count]=(ric_rings_seq_owner_op_t){old_id,RIC_RINGS_SEQ_OWNER_OFF,s->notes[i]};p->count++;}
        return RIC_RINGS_SEQ_OWNER_OK;
    }
    if((tr!=RIC_RINGS_SEQ_TRANSITION_NOTE&&tr!=RIC_RINGS_SEQ_TRANSITION_SLIDE&&
        tr!=RIC_RINGS_SEQ_TRANSITION_RATCHET)||!next_id||!n||
       !ric_rings_seq_owner_notes_valid(notes,n)||
       (tr==RIC_RINGS_SEQ_TRANSITION_SLIDE&&!old_n)) return RIC_RINGS_SEQ_OWNER_INVALID;
    /* Ratchets reattack the current chord under its existing owner. They
     * must not create a second owner or turn the previous gate into a new ID. */
    if(tr==RIC_RINGS_SEQ_TRANSITION_RATCHET) {
        if(!old_n||next_id!=old_id||n!=old_n) return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<n;i++) {
            if(notes[i]!=s->notes[i]) return RIC_RINGS_SEQ_OWNER_INVALID;
            p->ops[p->count++]=(ric_rings_seq_owner_op_t){old_id,RIC_RINGS_SEQ_OWNER_RETRIGGER,notes[i]};
        }
        return RIC_RINGS_SEQ_OWNER_OK;
    }
    if(tr==RIC_RINGS_SEQ_TRANSITION_SLIDE) {
        uint8_t kind;
        if(next_id!=old_id) return RIC_RINGS_SEQ_OWNER_INVALID;
        if(ric_rings_seq_owner_same_set(s,notes,n)) return RIC_RINGS_SEQ_OWNER_OK;
        kind=(old_n==1u && n==1u)?RIC_RINGS_SEQ_OWNER_PITCH:RIC_RINGS_SEQ_OWNER_CHORD_SLIDE;
        for(i=0;i<n;i++)
            p->ops[p->count++]=(ric_rings_seq_owner_op_t){old_id,kind,notes[i]};
        return RIC_RINGS_SEQ_OWNER_OK;
    }
    for(i=0;i<old_n;i++){p->ops[p->count]=(ric_rings_seq_owner_op_t){old_id,RIC_RINGS_SEQ_OWNER_OFF,s->notes[i]};p->count++;}
    for(i=0;i<n;i++){p->ops[p->count]=(ric_rings_seq_owner_op_t){next_id,RIC_RINGS_SEQ_OWNER_ON,notes[i]};p->count++;}
    return RIC_RINGS_SEQ_OWNER_OK;
}
static inline uint8_t ric_rings_seq_owner_apply(ric_rings_seq_owner_state_t *s,
    uint8_t tr,uint16_t next_id,const uint8_t *notes,uint32_t n,
    const ric_rings_seq_owner_plan_t *p)
{
    uint32_t i; uint8_t old_n;
    if(!s||!p||p->count>8u||s->count>4u||
       !ric_rings_seq_owner_notes_valid(s->notes,s->count)||
       ((s->count==0u)!=(s->owner_id==0u))) return RIC_RINGS_SEQ_OWNER_INVALID;
    old_n=s->count;
    if(tr==RIC_RINGS_SEQ_TRANSITION_TIE)
        return (!p->count&&!n&&!notes&&!next_id)?RIC_RINGS_SEQ_OWNER_OK:RIC_RINGS_SEQ_OWNER_INVALID;
    if(tr==RIC_RINGS_SEQ_TRANSITION_RELEASE) {
        if(n||notes||next_id||p->count!=old_n) return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<old_n;i++) if(p->ops[i].kind!=RIC_RINGS_SEQ_OWNER_OFF||
            p->ops[i].owner_id!=s->owner_id||p->ops[i].note!=s->notes[i]) return RIC_RINGS_SEQ_OWNER_INVALID;
        ric_rings_seq_owner_state_init(s); return RIC_RINGS_SEQ_OWNER_OK;
    }
    if(!notes||!n||n>4u||!ric_rings_seq_owner_notes_valid(notes,n)||
       !next_id) return RIC_RINGS_SEQ_OWNER_INVALID;
    if(tr==RIC_RINGS_SEQ_TRANSITION_RATCHET) {
        if(!old_n||next_id!=s->owner_id||n!=old_n||p->count!=n)
            return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<n;i++)
            if(notes[i]!=s->notes[i]||p->ops[i].kind!=RIC_RINGS_SEQ_OWNER_RETRIGGER||
               p->ops[i].owner_id!=s->owner_id||p->ops[i].note!=s->notes[i])
                return RIC_RINGS_SEQ_OWNER_INVALID;
        return RIC_RINGS_SEQ_OWNER_OK;
    }
    if(tr==RIC_RINGS_SEQ_TRANSITION_SLIDE) {
        uint8_t kind;
        uint32_t expected;
        if(!old_n || next_id!=s->owner_id) return RIC_RINGS_SEQ_OWNER_INVALID;
        expected=ric_rings_seq_owner_same_set(s,notes,n)?0u:n;
        kind=(old_n==1u && n==1u)?RIC_RINGS_SEQ_OWNER_PITCH:RIC_RINGS_SEQ_OWNER_CHORD_SLIDE;
        if(p->count!=expected) return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<expected;i++)
            if(p->ops[i].kind!=kind||p->ops[i].owner_id!=s->owner_id||
               p->ops[i].note!=notes[i]) return RIC_RINGS_SEQ_OWNER_INVALID;
        /* Even a silent reorder updates the producer snapshot so a following
         * ratchet sees the current step order rather than allocating a new ID. */
        s->count=(uint8_t)n;
        for(i=0;i<n;i++) s->notes[i]=notes[i];
        return RIC_RINGS_SEQ_OWNER_OK;
    }
    if(tr!=RIC_RINGS_SEQ_TRANSITION_NOTE&&tr!=RIC_RINGS_SEQ_TRANSITION_RATCHET)
        return RIC_RINGS_SEQ_OWNER_INVALID;
    if(p->count!=(uint32_t)old_n+n) return RIC_RINGS_SEQ_OWNER_INVALID;
    for(i=0;i<old_n;i++) if(p->ops[i].kind!=RIC_RINGS_SEQ_OWNER_OFF||
        p->ops[i].owner_id!=s->owner_id||p->ops[i].note!=s->notes[i]) return RIC_RINGS_SEQ_OWNER_INVALID;
    for(i=0;i<n;i++) if(p->ops[old_n+i].kind!=RIC_RINGS_SEQ_OWNER_ON||
        p->ops[old_n+i].owner_id!=next_id||p->ops[old_n+i].note!=notes[i]) return RIC_RINGS_SEQ_OWNER_INVALID;
    s->owner_id=next_id;s->count=(uint8_t)n;for(i=0;i<n;i++)s->notes[i]=notes[i];
    return RIC_RINGS_SEQ_OWNER_OK;
}
#endif
