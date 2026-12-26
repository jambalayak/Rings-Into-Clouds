/* SPDX-License-Identifier: GPL-3.0-only
 * Standalone streaming rate/event adapter for the pinned 48 kHz Rings DSP.
 * No production audio, mixer, Strummer or ABI integration is performed here.
 */
#ifndef RIC_RINGS_RATE_ADAPTER_H
#define RIC_RINGS_RATE_ADAPTER_H
#include <stdint.h>
#include "rings_rate_fir.h"
/* Reference switch is for controlled host/target A/B only. Production
 * retains all coefficients and serial accumulation order. */
#ifndef RIC_RATE_FIR_PRECOMPUTED
#define RIC_RATE_FIR_PRECOMPUTED 1
#endif
#if RIC_RATE_FIR_PRECOMPUTED
#include "rings_rate_fir_float.h"
typedef float ric_rate_fir_coeff_t;
#define RIC_RATE_UP_TABLE ric_rate_up_fir_float
#define RIC_RATE_DOWN_TABLE ric_rate_down_fir_float
static inline float ric_rate_fir_value(ric_rate_fir_coeff_t c) { return c; }
#else
typedef int32_t ric_rate_fir_coeff_t;
#define RIC_RATE_UP_TABLE ric_rate_up_fir
#define RIC_RATE_DOWN_TABLE ric_rate_down_fir
static inline float ric_rate_fir_value(ric_rate_fir_coeff_t c) {
 return (float)c*(1.0f/1073741824.0f);
}
#endif
#define RIC_RATE_FM_HZ_NUM 24000000u
#define RIC_RATE_FM_HZ_DEN 544u
#define RIC_RATE_RINGS_HZ 48000u
#define RIC_RATE_UP_L 136u
#define RIC_RATE_UP_M 125u
#define RIC_RATE_DOWN_L 125u
#define RIC_RATE_DOWN_M 136u
#define RIC_RATE_MAX_INPUT_BLOCK 128u
#define RIC_RATE_MAX_OUTPUT_BLOCK 141u
#define RIC_RATE_PART_MAX_FRAMES 24u
typedef struct {
 float history[2][RIC_RATE_HISTORY_TAPS];
 uint32_t write,phase,input_frames,output_frames;
 uint8_t direction;
} ric_rate_converter_t;
static inline uint32_t ric_rate_taps(const ric_rate_converter_t*s){return s->direction?RIC_RATE_DOWN_TAPS:RIC_RATE_UP_TAPS;}
static inline void ric_rate_converter_init(ric_rate_converter_t*s,uint8_t direction){
 uint32_t c,i;if(!s)return;
 for(c=0;c<2u;++c)for(i=0;i<RIC_RATE_HISTORY_TAPS;++i)s->history[c][i]=0.0f;
 s->write=0u;s->phase=0u;s->input_frames=0u;s->output_frames=0u;s->direction=direction?1u:0u;
}
static inline int32_t ric_rate_coefficient_direction(uint8_t direction,
                                                   uint32_t phase,
                                                   uint32_t tap){
 uint32_t l=direction?RIC_RATE_DOWN_L:RIC_RATE_UP_L;
 uint32_t half=direction?RIC_RATE_DOWN_PHASES:RIC_RATE_UP_PHASES;
 uint32_t taps=direction?RIC_RATE_DOWN_TAPS:RIC_RATE_UP_TAPS;
 if(!direction){
  if(phase<half)return ric_rate_up_fir[phase][tap];
  return ric_rate_up_fir[l-1u-phase][taps-1u-tap];
 }
 if(phase<half)return ric_rate_down_fir[phase][tap];
 return ric_rate_down_fir[l-1u-phase][taps-1u-tap];
}
static inline int32_t ric_rate_coefficient(const ric_rate_converter_t*s,uint32_t phase,uint32_t tap){
 return ric_rate_coefficient_direction(s->direction,phase,tap);
}

/* Mono input converter for the Rings exciter. The old bridge stored identical
 * left/right histories for this signal; one history is sufficient. */
typedef struct {
 float history[RIC_RATE_HISTORY_TAPS];
 uint32_t write,phase;
 uint8_t direction;
} ric_rate_mono_converter_t;
/* OwnerStream always converts FM-1 mono input upward to 48 kHz. Keep a
 * direction-specific state sized to the 24-tap interpolation FIR. */
typedef struct {
 float history[RIC_RATE_UP_TAPS];
 uint32_t write,phase;
} ric_rate_mono_up_converter_t;
static inline void ric_rate_mono_up_converter_init(ric_rate_mono_up_converter_t*s){
 uint32_t i;if(!s)return;
 for(i=0;i<RIC_RATE_UP_TAPS;++i)s->history[i]=0.0f;
 s->write=0u;s->phase=0u;
}
static inline uint32_t ric_rate_mono_up_converter_push(ric_rate_mono_up_converter_t*s,float input,float out[2]){
 uint32_t count=0u,tap,start;if(!s||!out)return 0u;
 s->history[s->write]=input;
 if (++s->write == RIC_RATE_UP_TAPS) s->write=0u;
 start=s->write;
 while(s->phase<RIC_RATE_UP_L&&count<2u){
  float accum=0.0f;
  uint32_t reverse=s->phase>=RIC_RATE_UP_PHASES;
  uint32_t row=reverse?RIC_RATE_UP_L-1u-s->phase:s->phase;
  for(tap=0;tap<RIC_RATE_UP_TAPS;++tap){
   uint32_t at=start+tap;
   if(at>=RIC_RATE_UP_TAPS)at-=RIC_RATE_UP_TAPS;
   uint32_t ci=reverse?RIC_RATE_UP_TAPS-1u-tap:tap;
   accum+=ric_rate_fir_value(RIC_RATE_UP_TABLE[row][ci])*s->history[at];
  }
  out[count++]=accum;s->phase+=RIC_RATE_UP_M;
 }
 s->phase-=RIC_RATE_UP_L;
 return count;
}
static inline void ric_rate_mono_converter_init(ric_rate_mono_converter_t*s,uint8_t direction){
 uint32_t i;if(!s)return;
 for(i=0;i<RIC_RATE_HISTORY_TAPS;++i)s->history[i]=0.0f;
 s->write=0u;s->phase=0u;s->direction=direction?1u:0u;
}
static inline uint32_t ric_rate_mono_converter_push(ric_rate_mono_converter_t*s,float input,float out[2]){
 uint32_t l,m,taps,start,count=0u,tap;if(!s||!out)return 0u;
 l=s->direction?RIC_RATE_DOWN_L:RIC_RATE_UP_L;
 m=s->direction?RIC_RATE_DOWN_M:RIC_RATE_UP_M;
 taps=s->direction?RIC_RATE_DOWN_TAPS:RIC_RATE_UP_TAPS;
 s->history[s->write]=input;
 if (++s->write == RIC_RATE_HISTORY_TAPS) s->write=0u;
 start=s->write+RIC_RATE_HISTORY_TAPS-taps;
 if(start>=RIC_RATE_HISTORY_TAPS)start-=RIC_RATE_HISTORY_TAPS;
 while(s->phase<l&&count<2u){
  float accum=0.0f;
  uint32_t half=s->direction?RIC_RATE_DOWN_PHASES:RIC_RATE_UP_PHASES;
  uint32_t reverse=s->phase>=half;
  uint32_t row=reverse?l-1u-s->phase:s->phase;
  const ric_rate_fir_coeff_t *coeffs=s->direction?RIC_RATE_DOWN_TABLE[row]:RIC_RATE_UP_TABLE[row];
  for(tap=0;tap<taps;++tap){
   uint32_t at=start+tap;
   if(at>=RIC_RATE_HISTORY_TAPS)at-=RIC_RATE_HISTORY_TAPS;
   uint32_t ci=reverse?taps-1u-tap:tap;
   accum+=ric_rate_fir_value(coeffs[ci])*s->history[at];
  }
  out[count++]=accum;s->phase+=m;
 }
 s->phase-=l;
 return count;
}
/* Zero-input fast paths are valid only after the corresponding FIR history
 * has been flushed to zero. They preserve phase and frame counters while
 * avoiding multiply-accumulate work; the history write cursor may remain fixed
 * because every stored sample is zero. */
static inline uint32_t ric_rate_mono_up_converter_push_zero(
    ric_rate_mono_up_converter_t *s, float out[2])
{
    uint32_t count = 0u;
    if (!s || !out) return 0u;
    while (s->phase < RIC_RATE_UP_L && count < 2u) {
        out[count++] = 0.0f;
        s->phase += RIC_RATE_UP_M;
    }
    s->phase -= RIC_RATE_UP_L;
    return count;
}
static inline uint32_t ric_rate_converter_push_zero(
    ric_rate_converter_t *s, float out_left[2], float out_right[2])
{
    uint32_t l, m, count = 0u;
    if (!s || !out_left || !out_right) return 0u;
    l = s->direction ? RIC_RATE_DOWN_L : RIC_RATE_UP_L;
    m = s->direction ? RIC_RATE_DOWN_M : RIC_RATE_UP_M;
    while (s->phase < l && count < 2u) {
        out_left[count] = 0.0f;
        out_right[count] = 0.0f;
        ++count;
        s->phase += m;
    }
    s->phase -= l;
    ++s->input_frames;
    s->output_frames += count;
    return count;
}
static inline uint32_t ric_rate_converter_push(ric_rate_converter_t*s,float left,float right,float out_left[2],float out_right[2]){
 uint32_t l,m,taps,start,count=0u,tap;if(!s||!out_left||!out_right)return 0u;
 l=s->direction?RIC_RATE_DOWN_L:RIC_RATE_UP_L;m=s->direction?RIC_RATE_DOWN_M:RIC_RATE_UP_M;taps=ric_rate_taps(s);
 s->history[0][s->write]=left;s->history[1][s->write]=right;if (++s->write == RIC_RATE_HISTORY_TAPS) s->write=0u;
 start=s->write+RIC_RATE_HISTORY_TAPS-taps;
 if(start>=RIC_RATE_HISTORY_TAPS)start-=RIC_RATE_HISTORY_TAPS;
 while(s->phase<l&&count<2u){
  float accum[2]={0.0f,0.0f};
  /* Resolve phase symmetry once per output, not once per tap. */
  uint32_t half=s->direction?RIC_RATE_DOWN_PHASES:RIC_RATE_UP_PHASES;
  uint32_t reverse=s->phase>=half;
  uint32_t row=reverse?l-1u-s->phase:s->phase;
  const ric_rate_fir_coeff_t *coeffs=s->direction?RIC_RATE_DOWN_TABLE[row]:RIC_RATE_UP_TABLE[row];
  uint32_t first=RIC_RATE_HISTORY_TAPS-start;
  if(first>taps)first=taps;
  uint32_t at=start;
  uint32_t ci=reverse?taps-1u:0u;
  uint32_t step=reverse?UINT32_MAX:1u;
  for(tap=0;tap<first;++tap,++at,ci+=step){
   float coeff=ric_rate_fir_value(coeffs[ci]);
   accum[0]+=coeff*s->history[0][at];
   accum[1]+=coeff*s->history[1][at];
  }
  for(at=0;tap<taps;++tap,++at,ci+=step){
   float coeff=ric_rate_fir_value(coeffs[ci]);
   accum[0]+=coeff*s->history[0][at];
   accum[1]+=coeff*s->history[1][at];
  }
  out_left[count]=accum[0];out_right[count]=accum[1];++count;s->phase+=m;
 }
 s->phase-=l;++s->input_frames;s->output_frames+=count;return count;
}
static inline int32_t ric_rate_convert_block(ric_rate_converter_t*s,const float*in_left,const float*in_right,uint32_t frames,float*out_left,float*out_right,uint32_t output_capacity){
 uint32_t i,n=0u,k,j,l,m,needed;float a[2],b[2];
 if(!s||!in_left||!in_right||!out_left||!out_right||frames>RIC_RATE_MAX_INPUT_BLOCK||output_capacity>RIC_RATE_MAX_OUTPUT_BLOCK)return -1;
 l=s->direction?RIC_RATE_DOWN_L:RIC_RATE_UP_L;m=s->direction?RIC_RATE_DOWN_M:RIC_RATE_UP_M;
 needed=frames?((frames*l-s->phase+m-1u)/m):0u;if(needed>output_capacity)return -1;
 for(i=0;i<frames;++i){k=ric_rate_converter_push(s,in_left[i],in_right[i],a,b);for(j=0;j<k;++j){out_left[n]=a[j];out_right[n]=b[j];++n;}}
 return (int32_t)n;
}
/* Nearest rational sample index plus rounded causal FIR group delay. Absolute
 * indices are independent of block partition. Caller queues/dispatches it. */
static inline uint64_t ric_rate_event_frame(uint64_t input_frame,uint8_t direction){
 uint32_t l=direction?RIC_RATE_DOWN_L:RIC_RATE_UP_L,m=direction?RIC_RATE_DOWN_M:RIC_RATE_UP_M;
 uint32_t taps=direction?RIC_RATE_DOWN_TAPS:RIC_RATE_UP_TAPS;
 uint64_t mapped=(input_frame*l+m/2u)/m;
 uint64_t delay=((uint64_t)(taps-1u)*l+m)/(2u*m);
 return mapped+delay;
}
static inline uint32_t ric_rate_part_chunk(uint32_t remaining){return remaining>RIC_RATE_PART_MAX_FRAMES?RIC_RATE_PART_MAX_FRAMES:remaining;}
#endif
