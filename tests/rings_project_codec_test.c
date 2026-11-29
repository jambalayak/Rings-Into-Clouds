#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/src/rings_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
static int same(const ric_rings_project_state_t *a,const ric_rings_project_state_t *b)
{
 return ric_rings_float_bits(a->structure)==ric_rings_float_bits(b->structure)&&
 ric_rings_float_bits(a->brightness)==ric_rings_float_bits(b->brightness)&&
 ric_rings_float_bits(a->damping)==ric_rings_float_bits(b->damping)&&
 ric_rings_float_bits(a->position)==ric_rings_float_bits(b->position)&&
 a->model==b->model&&a->polyphony==b->polyphony&&a->bypass==b->bypass;
}
int main(void)
{
 ric_rings_project_state_t a,b,old;uint8_t bytes[RIC_RINGS_PROJECT_CODEC_SIZE];int bad=0;unsigned model;
 memset(&a,0,sizeof a);a.structure=.125f;a.brightness=.875f;a.damping=.42f;a.position=.76f;a.polyphony=4u;a.bypass=1u;
 for(model=0;model<RIC_RINGS_MODEL_COUNT;model++){
  a.model=(uint8_t)model;
  bad+=check("each of the five approved Rings models encodes",ric_rings_project_encode(bytes,sizeof bytes,&a));
  memset(&b,0,sizeof b);
  bad+=check("Rings patch and model round-trip exactly",ric_rings_project_decode(bytes,sizeof bytes,&b)&&same(&a,&b));
 }
 old=b;
 bad+=check("truncated Rings state rejected atomically",!ric_rings_project_decode(bytes,sizeof bytes-1u,&b)&&same(&old,&b));
 a.model=5u;bad+=check("String-and-Reverb sixth model excluded",!ric_rings_project_encode(bytes,sizeof bytes,&a));
 a.model=0u;a.polyphony=0u;bad+=check("zero polyphony rejected",!ric_rings_project_encode(bytes,sizeof bytes,&a));
 a.polyphony=5u;bad+=check("polyphony above four rejected",!ric_rings_project_encode(bytes,sizeof bytes,&a));
 a.polyphony=4u;a.bypass=2u;bad+=check("invalid bypass rejected",!ric_rings_project_encode(bytes,sizeof bytes,&a));
 a.bypass=0u;a.position=ric_rings_bits_float(0x7f800000u);bad+=check("infinite patch parameter rejected",!ric_rings_project_encode(bytes,sizeof bytes,&a));
 a.position=.5f;a.structure=-.01f;bad+=check("out-of-range patch parameter rejected",!ric_rings_project_encode(bytes,sizeof bytes,&a));
 return bad?1:0;
}
