#!/usr/bin/env python3
"""Stage 11D control-rate Marbles random behaviour and compact UI feedback.
Beta parameterization from Mutable Instruments Marbles lookup_tables.py
(pin f4cfa7697095a28d292bff758beb51deb49b5a86), copyright 2015 Emilie Gillet;
MIT notice retained in orbiter_output_profile.PACK. Quantiles generated with
SciPy, 33 midpoint samples per cell, quantized to the existing 7-bit CV.
Not a copy of the original DSP or panel artwork.
"""
RANDOM = r"""
/* Compact inverse-CDF table: 5 bias points, 8 spread points, 33 quantiles.
 * Bias symmetry supplies the other half. A 7-bit CV is the native domain. */
static const uint8_t rs_orb_beta[5][8][33]={
{
 {5,6,6,6,7,7,7,7,7,7,7,8,8,8,8,8,8,8,8,8,9,9,9,9,9,9,9,9,10,10,10,11,11},
 {8,11,12,14,15,15,16,17,18,18,19,20,20,21,22,22,23,24,24,25,26,26,27,28,29,30,31,32,33,35,37,40,45},
 {4,7,9,11,13,14,16,17,19,20,21,23,24,26,27,28,30,31,33,35,36,38,40,42,44,46,48,51,54,58,62,68,79},
 {2,5,7,9,10,12,14,15,17,19,20,22,23,25,27,29,30,32,34,36,38,40,42,45,47,50,53,56,60,64,69,77,89},
 {1,3,4,6,8,9,11,13,15,16,18,20,22,24,26,28,30,32,34,37,39,42,45,47,50,54,57,61,66,71,77,85,99},
 {0,1,2,4,5,6,8,10,11,13,15,17,19,21,24,26,28,31,34,37,40,43,46,50,54,58,62,67,72,78,86,95,108},
 {0,0,1,2,2,3,5,6,8,9,11,13,15,18,20,23,26,29,32,36,39,43,47,52,56,61,67,73,79,86,94,104,116},
 {0,0,0,0,1,1,2,3,4,5,7,9,11,13,16,18,22,25,29,33,37,42,47,53,59,65,72,79,87,95,103,112,122}
},
{
 {14,15,16,16,16,17,17,17,17,17,17,18,18,18,18,18,18,19,19,19,19,19,19,20,20,20,20,20,21,21,21,22,23},
 {16,20,22,23,24,25,26,27,28,29,30,31,32,32,33,34,35,35,36,37,38,39,39,40,41,42,44,45,46,48,50,53,58},
 {8,12,16,18,20,22,24,26,28,29,31,33,34,36,37,39,41,42,44,46,48,49,51,53,55,58,60,63,66,69,74,79,89},
 {5,9,12,15,17,20,22,24,26,28,30,31,33,35,37,39,41,43,45,47,49,52,54,56,59,62,65,68,71,76,81,87,98},
 {3,6,9,11,14,16,18,21,23,25,27,29,32,34,36,39,41,43,46,48,51,54,56,59,63,66,69,73,77,82,88,95,106},
 {1,3,5,7,10,12,14,17,19,21,24,26,29,32,34,37,40,43,46,49,52,55,59,63,66,70,75,79,84,90,96,103,114},
 {0,1,2,4,6,8,10,12,14,17,19,22,25,28,31,35,38,41,45,49,53,57,61,66,70,75,80,86,91,97,104,111,120},
 {0,0,1,2,3,4,5,7,9,12,14,17,20,23,27,31,35,39,43,48,53,58,63,69,75,81,87,93,99,105,112,118,124}
},
{
 {29,30,31,31,32,32,32,32,33,33,33,33,33,34,34,34,34,34,35,35,35,35,35,36,36,36,36,37,37,37,38,39,40},
 {26,30,32,34,35,37,38,39,40,41,42,43,44,44,45,46,47,48,49,49,50,51,52,53,54,55,56,58,59,61,63,66,71},
 {13,19,23,26,28,31,33,35,37,39,41,42,44,46,48,49,51,53,54,56,58,60,62,64,66,68,71,73,76,80,84,89,98},
 {9,15,19,22,25,27,30,32,34,37,39,41,43,45,47,49,51,53,55,58,60,62,64,67,69,72,75,78,81,85,90,96,105},
 {5,10,14,17,20,23,26,29,31,34,36,39,41,44,46,49,51,54,56,59,62,64,67,70,73,76,80,83,87,92,97,103,112},
 {2,6,9,12,15,18,21,24,27,30,33,36,39,42,45,48,51,54,57,60,63,67,70,74,77,81,85,89,94,98,104,110,118},
 {1,3,5,8,10,13,16,19,22,25,28,32,35,39,42,46,50,53,57,61,65,69,73,78,82,86,91,96,101,106,111,117,123},
 {0,1,2,4,6,8,10,13,16,19,23,27,30,34,39,43,48,52,57,62,67,72,77,82,87,93,98,103,108,113,118,122,126}
},
{
 {43,45,45,46,46,46,47,47,47,48,48,48,48,48,49,49,49,49,50,50,50,50,50,51,51,51,51,52,52,53,53,54,55},
 {33,38,40,42,44,45,47,48,49,50,51,52,53,53,54,55,56,57,58,59,60,60,61,62,63,64,66,67,68,70,72,75,80},
 {17,24,28,31,34,37,39,41,43,45,47,49,51,53,54,56,58,60,62,63,65,67,69,71,73,75,78,80,83,86,90,95,103},
 {12,19,23,27,30,33,36,38,41,43,45,47,50,52,54,56,58,60,62,65,67,69,71,74,76,79,81,84,88,91,96,101,109},
 {7,13,18,22,25,29,32,34,37,40,43,45,48,50,53,56,58,61,63,66,69,71,74,77,80,83,86,89,93,97,102,107,116},
 {4,8,13,16,20,23,27,30,33,36,39,42,46,49,52,55,58,61,64,67,71,74,77,81,84,88,91,95,99,104,108,114,121},
 {1,4,7,11,14,17,21,24,28,31,35,39,42,46,50,54,57,61,65,69,73,77,81,85,89,93,97,102,106,110,115,119,124},
 {0,2,3,6,8,11,15,18,22,26,30,34,38,43,47,52,57,61,66,71,76,81,86,90,95,100,104,109,113,117,120,124,126}
},
{
 {57,59,59,60,60,61,61,61,62,62,62,62,63,63,63,63,64,64,64,64,64,65,65,65,65,66,66,66,67,67,68,68,70},
 {40,45,48,50,51,53,54,55,56,57,58,59,60,61,62,63,64,64,65,66,67,68,69,70,71,72,73,74,76,77,79,82,87},
 {20,28,32,36,39,42,44,46,49,51,53,55,56,58,60,62,64,65,67,69,71,72,74,76,78,81,83,85,88,91,95,99,107},
 {15,22,27,31,35,38,41,43,46,48,50,53,55,57,59,61,64,66,68,70,72,74,77,79,81,84,86,89,92,96,100,105,112},
 {9,16,21,26,29,33,36,39,42,45,48,50,53,56,58,61,64,66,69,71,74,77,79,82,85,88,91,94,98,101,106,111,118},
 {5,11,15,20,24,27,31,34,38,41,44,48,51,54,57,60,64,67,70,73,76,79,83,86,89,93,96,100,103,107,112,116,122},
 {2,6,10,13,17,21,25,29,33,37,40,44,48,52,56,60,64,67,71,75,79,83,87,90,94,98,102,106,110,114,117,121,125},
 {1,2,5,8,11,15,18,22,27,31,35,40,45,49,54,59,63,68,73,78,82,87,92,96,100,105,109,112,116,119,122,125,126}
}
};

static inline unsigned rs_orb_lerp(unsigned a,unsigned b,unsigned f,unsigned n){
    return (a*(n-f)+b*f+n/2)/n;
}
static inline unsigned rs_orb_beta_cell(unsigned b,unsigned s,unsigned u){
    if(b==4u&&s==6u)return u>>9;
    unsigned pos=u*32u,idx=pos>>16,f=pos&65535u;
    return rs_orb_lerp(rs_orb_beta[b][s][idx],rs_orb_beta[b][s][idx+1],f,65536u);
}
static inline unsigned rs_orb_dist(unsigned spread,unsigned bias,unsigned u){
    /* Controls are 0..65535. The midpoint is the bell-shaped beta(2,2),
     * 3/4 is uniform, maximum is a biased two-outcome random gate. */
    if(!spread)return (bias*127u+32767u)/65535u;
    /* Exact uniform detent at the neutral-bias, three-quarter-spread anchor. */
    if(spread>=49151u&&spread<=49152u&&bias>=32767u&&bias<=32768u)return u>>9;
    if(spread==65535u)return bias==65535u||u>=65536u-bias?127u:0u;
    unsigned flip=bias>32767u;
    if(flip){bias=65535u-bias;u=65535u-u;}
    unsigned bp=bias*8u,bi=bp>>16,bf=bp&65535u;
    unsigned sp=spread*8u,si=sp>>16,sf=sp&65535u;
    unsigned a=rs_orb_beta_cell(bi,si,u),b=rs_orb_beta_cell(bi+1,si,u);
    if(si==0){
        a=(bi==0?0u:(bi*127u+4u)/8u);
        b=((bi+1u)*127u+4u)/8u;
    }
    unsigned c,d;
    if(si==7){
        /* Quantile must be monotone: high outcomes occupy the upper tail. */
        c=u>=65536u-bi*8192u?127u:0u;
        d=u>=65536u-(bi+1u)*8192u?127u:0u;
    }else{
        c=rs_orb_beta_cell(bi,si+1,u);d=rs_orb_beta_cell(bi+1,si+1,u);
    }
    unsigned v=rs_orb_lerp(rs_orb_lerp(a,b,bf,65536u),rs_orb_lerp(c,d,bf,65536u),sf,65536u);
    return flip?127u-v:v;
}
static inline unsigned rs_orb_length(unsigned v){return 1u+(v*15u+500u)/1000u;}
static inline unsigned rs_orb_length_step(unsigned v,int delta){
    int n=(int)rs_orb_length(v)-1+delta;
    if(n<0)n=0;
    if(n>15)n=15;
    return ((unsigned)n*1000u+7u)/15u;
}
static inline uint32_t rs_orb_scramble(uint32_t x){
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
}
"""
# Replace only the embedded core after all prior overlays have applied. No changes
# to older milestone sources or the standard sequencer / DSP paths.
CORE = r"""
#define MARBLES_SEQUENCE_MAX 16u
typedef struct {
    uint32_t rng, memory[MARBLES_SEQUENCE_MAX];
    uint8_t step, head;
    int16_t phase;
} marbles_engine_t;
typedef struct {
    uint32_t interval_samples;
    uint8_t note,gate,pulse,step;
} marbles_event_t;
static inline uint32_t marbles_random(marbles_engine_t *e){
    uint32_t x=e->rng?e->rng:0x6d2b79f5u;
    x^=x<<13;x^=x>>17;x^=x<<5;return e->rng=x;
}
static inline void marbles_engine_init(marbles_engine_t *e,uint32_t seed){
    e->rng=seed;e->step=0;e->head=0;e->phase=0;
    for(unsigned i=0;i<16;i++)e->memory[i]=marbles_random(e);
}
/* Fresh random words enter a rolling history. Midpoint is loop lock;
 * clockwise shuffles the same history. Bias/spread remap stored choices. */
static uint32_t rs_orb_choice(marbles_engine_t *e,unsigned length,unsigned deja){
    unsigned distance=deja<32768u?32768u-deja:deja-32768u;
    /* Virtual centre notch: the physical midpoint is easy to find. */
    if(distance<1311u)distance=0;
    else distance=(distance-1311u)*32768u/(32768u-1311u);
    unsigned chance=(distance*distance)>>14;
    unsigned mutate=(marbles_random(e)>>16)<chance;
    if(deja<32768u&&mutate){
        e->memory[e->head]=marbles_random(e);
        e->head=(e->head+1u)&15u;e->step=(uint8_t)(length-1u);
    }else if(deja>=32768u&&mutate){
        e->step=(uint8_t)(((marbles_random(e)>>16)*length)>>16);
    }else{
        e->step=(uint8_t)((e->step+1u)%length);
    }
    return e->memory[(e->head+16u-length+e->step)&15u];
}
/* Phase displacement rather than a random walk in tempo: low settings
 * gently lag/catch up, max yields broad irregular intervals. Difference
 * of bounded offsets keeps the long-term master phase close to the grid. */
static uint32_t rs_orb_jitter(marbles_engine_t *e,unsigned jitter,uint32_t interval,unsigned u){
    if(!jitter){e->phase=0;return interval;}
    unsigned j=(jitter*jitter)>>16;j=(j*j)>>16;
    int next=((int)rs_orb_dist(32768u,32768u,u)-64)*(int)(j>>2)/64;
    int diff=next-e->phase;e->phase=(int16_t)next;
    int32_t change=(int32_t)(interval/32u)*diff/1024;
    return (uint32_t)((int32_t)interval+change);
}
static __attribute__((noinline)) marbles_event_t marbles_engine_next(
        marbles_engine_t *e,const marbles_control_t *c,uint32_t base_samples){
    unsigned len=1u+((uint32_t)c->value[MARBLES_CLOCK_LENGTH]*15u+32767u)/65535u;
    uint32_t word=rs_orb_choice(e,len,c->value[MARBLES_RANDOM_DEJA_VU]);
    uint32_t g=rs_orb_scramble(word^0x9e3779b9u);
    unsigned note=rs_orb_dist(c->value[MARBLES_RANDOM_SPREAD],c->value[MARBLES_RANDOM_BIAS],word>>16);
    unsigned bias=c->value[MARBLES_RANDOM_T];
    unsigned gate=bias==0u?1u:bias==65535u?0u:(g>>16)>=bias;
    uint32_t interval=rs_orb_jitter(e,c->value[MARBLES_CLOCK_JITTER],base_samples,rs_orb_scramble(word^0xa511e9b3u)>>16);
    marbles_event_t out={interval,(uint8_t)note,(uint8_t)gate,1u,e->step};
    return out;
}
"""
GRAPH = r"""
/* Probability and example CV sequence share the actual sampler. This is a
 * deterministic preview, not the transport RNG or a recording of the output. */
static void rs_orb_distribution_graph(unsigned spread,unsigned bias){
    unsigned bins[12]={0},peak=1;
    spread=spread*65535u/1000u;bias=bias*65535u/1000u;
    for(unsigned i=0;i<96;i++){
        unsigned v=rs_orb_dist(spread,bias,(i*65536u+32768u)/96u);
        unsigned b=v*12u/128u;
        if(++bins[b]>peak)peak=bins[b];
    }
    for(unsigned b=0;b<12;b++){
        unsigned h=(bins[b]*9u+peak-1u)/peak;
        if(h)cv_rect(76+b*5,11-h,4,h,RGB(220,80,135));
    }
    cv_line(75,11,136,11,C_LINE);
    int previous=17;
    for(unsigned i=0;i<30;i++){
        unsigned v=rs_orb_dist(spread,bias,rs_orb_scramble(0x31415926u+i)>>16);
        int y=21-(int)(v*8u/127u),x=76+2*(int)i;
        if(i){cv_line(x-2,previous,x,previous,RS_PANEL_JADE);cv_line(x,previous,x,y,RS_PANEL_JADE);}
        previous=y;
    }
}
"""
