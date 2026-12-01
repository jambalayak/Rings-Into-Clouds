/* SPDX-License-Identifier: GPL-3.0-only
 * Native project slot boundary against the simulated A/B NOR store. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define __attribute__(x)
static uint8_t nor[0x100000];
static int st_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst,nor+off,n); return 0; }
static int st_erase(uint32_t off) { memset(nor+off,0xFF,4096); return 0; }
static int st_prog(uint32_t off,const void *src,uint32_t n) {
    const uint8_t *s=(const uint8_t *)src;uint32_t i;
    if((off&0xFFu)+n>256u)return -1;
    for(i=0;i<n;i++)nor[off+i]&=s[i];
    return 0;
}
#include "../firmware/src/storage.c"
#include "../firmware/src/project_slot_store.h"

typedef struct { uint32_t object; int fail_write; } slot_context_t;
static int slot_read(void *v,uint8_t *dst,size_t cap) {
    slot_context_t *c=(slot_context_t *)v;
    return st_load(c->object,dst,(uint32_t)cap);
}
static int slot_write(void *v,const uint8_t *src,size_t n) {
    slot_context_t *c=(slot_context_t *)v;
    return c->fail_write ? -1 : st_save(c->object,src,(uint32_t)n);
}
static int check(const char *name,int ok) {
    printf("%-58s %s\n",name,ok?"ok":"FAIL");return ok?0:1;
}
static void init_bundle(ric_project_bundle_state_t *s) {
    memset(s,0,sizeof *s);
    s->rings.polyphony=1u;
    marbles_control_init(&s->marbles_control);
    marbles_engine_init(&s->marbles_engine,0x12345678u);
    s->clouds.mode=0u;s->clouds.quality=0u;
    s->global.bpm=120u;s->song.count=1u;s->song.row[0]=(ric_song_chain_row_t){0u,1u,2u};
 s->sequence.rings=(ric_sequence_timing_t){16,2,0,64,1,0};s->sequence.drums=(ric_sequence_timing_t){16,2,0,64,1,0};
}
static int same_bundle(const ric_project_bundle_state_t *a,const ric_project_bundle_state_t *b,
                       uint8_t *x,uint8_t *y) {
    size_t nx=0,ny=0;
    return ric_project_bundle_encode(x,RIC_PROJECT_BUNDLE_SIZE,a,&nx) &&
           ric_project_bundle_encode(y,RIC_PROJECT_BUNDLE_SIZE,b,&ny) &&
           nx==ny && !memcmp(x,y,nx);
}
int main(void) {
    slot_context_t c={OBJ_PROJECT0,0};
    ric_project_bundle_state_t a,b,before,scratch;
    uint8_t staging[RIC_PROJECT_BUNDLE_SIZE],compare[RIC_PROJECT_BUNDLE_SIZE],payload[RIC_PROJECT_BUNDLE_PAYLOAD_SIZE];
    uint8_t old[3840],bad[RIC_PROJECT_BUNDLE_SIZE];
    size_t n=0;int fails=0;
    memset(nor,0xFF,sizeof nor);init_bundle(&a);init_bundle(&b);
    fails+=check("empty slot rejected",!ric_project_slot_load(&b,staging,sizeof staging,slot_read,&c));
    fails+=check("native project validates before A/B commit",
        ric_project_slot_save(&a,staging,sizeof staging,slot_write,&c));
    memset(&b,0xA5,sizeof b);
    fails+=check("native slot loads as complete eight-section bundle",
        ric_project_slot_load(&b,staging,sizeof staging,slot_read,&c)&&same_bundle(&a,&b,staging,compare));
    fails+=check("caller-workspace slot loader validates a native source without large stack locals",
        ric_project_slot_load_scratch(&scratch,staging,sizeof staging,payload,sizeof payload,slot_read,&c)&&same_bundle(&a,&scratch,staging,compare));
    fails+=check("zero-copy slot loader reads and validates a native source",
        ric_project_slot_load_view(&scratch,staging,sizeof staging,slot_read,&c)&&same_bundle(&a,&scratch,staging,compare));
    before=b;
    memset(old,0x5A,sizeof old);old[0]='F';old[1]='U';old[2]='N';old[3]='A';
    fails+=check("legacy FUN10 payload rejected without migration",
        st_save(c.object,old,sizeof old)==0 &&
        !ric_project_slot_load(&b,staging,sizeof staging,slot_read,&c)&&
        same_bundle(&before,&b,staging,compare));
    fails+=check("malformed native envelope rejected even with valid flash CRC",
        ric_project_bundle_encode(bad,sizeof bad,&a,&n) &&
        (bad[n-1u]^=1u,st_save(c.object,bad,(uint32_t)n)==0) &&
        !ric_project_slot_load(&b,staging,sizeof staging,slot_read,&c)&&
        same_bundle(&before,&b,staging,compare));
    c.fail_write=1;
    fails+=check("failed flash commit reported without success",
        !ric_project_slot_save(&a,staging,sizeof staging,slot_write,&c));
    c.fail_write=0;
    fails+=check("undersized staging rejected before flash access",
        !ric_project_slot_save(&a,staging,sizeof staging-1u,slot_write,&c));
    return fails?1:0;
}
