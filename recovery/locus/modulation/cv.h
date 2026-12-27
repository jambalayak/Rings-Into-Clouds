/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded, sparse shared CV routing. Standalone validation engine.
 * Source domain bipolar Q15 except ENV, which is unipolar Q15.
 * Route identities are stable symbolic IDs, not production parameter indexes.
 */
#ifndef RS_CV_H
#define RS_CV_H
#include <stdint.h>
#define RS_CV_CAPACITY 24u
enum { RS_CV_X1,RS_CV_X2,RS_CV_X3,RS_CV_Y,RS_CV_LFO1,RS_CV_LFO2,RS_CV_LFO3,RS_CV_LFO4,RS_CV_ENV,RS_CV_SOURCES };
enum { RS_CV_RES_FREQ,RS_CV_RES_STRUCT,RS_CV_RES_BRIGHT,RS_CV_RES_DAMP,RS_CV_RES_POS,
       RS_CV_SKY_POS,RS_CV_SKY_SIZE,RS_CV_SKY_PITCH,RS_CV_SKY_DENS,RS_CV_SKY_TEX,RS_CV_SKY_BLEND,
       RS_CV_SKY_SPREAD,RS_CV_SKY_FB,RS_CV_DESTINATIONS };
enum { RS_CV_FM_VOICE=3 };
typedef struct { uint8_t source,destination; int8_t amount; } rs_cv_route_t;
typedef struct { rs_cv_route_t route[RS_CV_CAPACITY]; uint8_t count; } rs_cv_t;
static inline void rs_cv_init(rs_cv_t *m){*m=(rs_cv_t){0};}
static inline int rs_cv_valid(unsigned src,unsigned dst,int amount){
    return src<RS_CV_SOURCES&&dst<RS_CV_DESTINATIONS&&amount>=-100&&amount<=100;
}
/* Add/update or remove by stable identity; never partially mutate on error. */
static inline int rs_cv_set(rs_cv_t *m,unsigned src,unsigned dst,int amount){
    if(!rs_cv_valid(src,dst,amount)||m->count>RS_CV_CAPACITY)return 0;
    for(unsigned i=0;i<m->count;i++){
        rs_cv_route_t *r=&m->route[i];
        if(r->source==src&&r->destination==dst){
            if(amount){r->amount=(int8_t)amount;return 1;}
            for(unsigned j=i+1;j<m->count;j++)m->route[j-1]=m->route[j];
            m->route[--m->count]=(rs_cv_route_t){0};return 1;
        }
    }
    if(!amount)return 1;
    if(m->count==RS_CV_CAPACITY)return 0;
    m->route[m->count++]=(rs_cv_route_t){(uint8_t)src,(uint8_t)dst,(int8_t)amount};
    return 1;
}
static inline int rs_cv_validate(const rs_cv_t *m){
    if(m->count>RS_CV_CAPACITY)return 0;
    for(unsigned i=0;i<m->count;i++){
        const rs_cv_route_t *r=&m->route[i];
        if(!r->amount||!rs_cv_valid(r->source,r->destination,r->amount))return 0;
        for(unsigned j=0;j<i;j++)if(m->route[j].source==r->source&&m->route[j].destination==r->destination)return 0;
    }
    return 1;
}
/* Guard at evaluation, not merely the page or patch editor. A saved ENV
 * route targeting Resonator is dormant in every model except FM Voice.
 * Sky destinations remain available; drums need real per-voice integration. */
static inline int rs_cv_allowed(unsigned src,unsigned dst,unsigned model){
    if(src>=RS_CV_SOURCES||dst>=RS_CV_DESTINATIONS)return 0;
    return src!=RS_CV_ENV||dst>RS_CV_RES_POS||model==RS_CV_FM_VOICE;
}
/* Evaluate all active routes once. Units are Q15 * signed percent.
 * Fan-in sums before scaling; no individual clipping of route sums.
 * Caller snapshots/validates config at a control boundary. */
static inline void rs_cv_sum(const rs_cv_t *m,const int16_t source[RS_CV_SOURCES],unsigned model,
                             int32_t sum[RS_CV_DESTINATIONS]){
    for(unsigned d=0;d<RS_CV_DESTINATIONS;d++)sum[d]=0;
    if(m->count>RS_CV_CAPACITY)return;
    for(unsigned i=0;i<m->count;i++){
        const rs_cv_route_t *r=&m->route[i];
        if(!rs_cv_valid(r->source,r->destination,r->amount)||
           !rs_cv_allowed(r->source,r->destination,model))continue;
        int32_t v=source[r->source];
        if(v<-32767)v=-32767;
        if(r->source==RS_CV_ENV&&v<0)v=0;
        sum[r->destination]+=v*r->amount;
    }
}
/* Native parameter domains: tune and Sky pitch are semitones. Full-depth
 * pitch modulation spans 12 semitones; remaining native controls use 0..1000.
 * The Sky feedback safety range may be tightened by the integration adapter.
 * Round once after fan-in; effective values never write the base values. */
static inline int32_t rs_cv_effective(unsigned dst,int32_t base,int32_t sum){
    if(!sum||dst>=RS_CV_DESTINATIONS)return base;
    const int32_t pitch=(dst==RS_CV_RES_FREQ||dst==RS_CV_SKY_PITCH);
    const int32_t span=pitch?12:1000;
    /* Split integer/remainder: the remainder * span + half fits uint32_t.
     * Avoid a costly 64-bit divide on the native 32-bit audio target. */
    const uint32_t d=3276700u;
    uint32_t magnitude=sum<0?0u-(uint32_t)sum:(uint32_t)sum;
    uint32_t max_sum=d*RS_CV_CAPACITY;
    if(magnitude>max_sum)magnitude=max_sum;
    uint32_t scaled=(magnitude/d)*(uint32_t)span+
                    ((magnitude%d)*(uint32_t)span+d/2u)/d;
    int32_t delta=sum<0?-(int32_t)scaled:(int32_t)scaled;
    int32_t lo=pitch?-24:0,hi=pitch?24:1000;
    if(base<lo-delta)return lo;
    if(base>hi-delta)return hi;
    return base+delta;
}
#endif
