/* SPDX-License-Identifier: GPL-3.0-only
 * Host-testable model of the legacy sequencer's note-owner transitions.
 * Planning helper only; it is not connected to the audio renderer.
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
       RIC_RINGS_SEQ_OWNER_RETRIGGER = 3u };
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
/* Plans preserve legacy order: SLIDE ON-all then OFF-old-only; ordinary NOTE
 * and RATCHET OFF-old-all then ON-new-all; TIE emits nothing; RELEASE OFF-all.
 * The caller commits only a fully validated plan. */
static inline uint8_t ric_rings_seq_owner_plan(const ric_rings_seq_owner_state_t *s,
    uint8_t tr, uint16_t next_id, const uint8_t *notes, uint32_t n,
    ric_rings_seq_owner_plan_t *p)
{
    uint32_t i,j; uint8_t old_n; uint16_t old_id;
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
        for(i=0;i<n;i++){p->ops[p->count]=(ric_rings_seq_owner_op_t){old_id,RIC_RINGS_SEQ_OWNER_ON,notes[i]};p->count++;}
        for(i=0;i<old_n;i++){for(j=0;j<n&&notes[j]!=s->notes[i];j++);if(j==n){p->ops[p->count]=(ric_rings_seq_owner_op_t){old_id,RIC_RINGS_SEQ_OWNER_OFF,s->notes[i]};p->count++;}}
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
    uint32_t i,j; uint8_t old_n;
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
        uint32_t expected=n;
        if(!old_n||p->count<n) return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<n;i++) if(p->ops[i].kind!=RIC_RINGS_SEQ_OWNER_ON||
            p->ops[i].owner_id!=s->owner_id||p->ops[i].note!=notes[i]) return RIC_RINGS_SEQ_OWNER_INVALID;
        for(i=0;i<old_n;i++){for(j=0;j<n&&notes[j]!=s->notes[i];j++);if(j==n)expected++;}
        if(p->count!=expected) return RIC_RINGS_SEQ_OWNER_INVALID;
        j=n;
        for (i = 0; i < old_n; i++) {
            uint32_t k;
            for (k = 0; k < n && notes[k] != s->notes[i]; k++) {}
            if (k == n) {
                if (p->ops[j].kind != RIC_RINGS_SEQ_OWNER_OFF ||
                    p->ops[j].owner_id != s->owner_id ||
                    p->ops[j].note != s->notes[i])
                    return RIC_RINGS_SEQ_OWNER_INVALID;
                j++;
            }
        }
        s->count = (uint8_t)n;
        for (i = 0; i < n; i++) s->notes[i] = notes[i];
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
