#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/src/clouds_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
static int same(const ric_clouds_project_state_t *a,const ric_clouds_project_state_t *b)
{
 const float *x=&a->params.position,*y=&b->params.position;unsigned i;
 for(i=0;i<9;i++)if(ric_clouds_float_bits(x[i])!=ric_clouds_float_bits(y[i]))return 0;
 return a->params.freeze==b->params.freeze&&a->mode==b->mode&&a->bypass==b->bypass&&a->quality==b->quality;
}
int main(void)
{
 ric_clouds_project_state_t a,b,old;uint8_t bytes[RIC_CLOUDS_PROJECT_CODEC_SIZE];int bad=0;unsigned mode;
 memset(&a,0,sizeof a);
 a.params.position=.125f;a.params.size=.875f;a.params.pitch=-12.5f;a.params.density=.42f;
 a.params.texture=.76f;a.params.dry_wet=.9f;a.params.stereo_spread=.33f;
 a.params.feedback=.21f;a.params.reverb=.18f;a.params.freeze=1u;a.bypass=0u;a.quality=0u;
 for(mode=0;mode<RIC_CLOUDS_MODE_COUNT;mode++){
   a.mode=(uint8_t)mode;
   bad+=check("all four Clouds playback modes encode",ric_clouds_project_encode(bytes,sizeof bytes,&a));
   memset(&b,0,sizeof b);
   bad+=check("Clouds controls round-trip exactly",ric_clouds_project_decode(bytes,sizeof bytes,&b)&&same(&a,&b));
 }
 old=b;
 bad+=check("truncated Clouds state rejected atomically",!ric_clouds_project_decode(bytes,sizeof bytes-1u,&b)&&same(&old,&b));
 a.mode=4u;bad+=check("unknown Clouds mode rejected",!ric_clouds_project_encode(bytes,sizeof bytes,&a));
 a.mode=0u;a.quality=1u;bad+=check("reduced-quality/mono profile rejected",!ric_clouds_project_encode(bytes,sizeof bytes,&a));
 a.quality=0u;a.bypass=2u;bad+=check("invalid bypass rejected",!ric_clouds_project_encode(bytes,sizeof bytes,&a));
 a.bypass=0u;a.params.position=ric_clouds_bits_float(0x7f800000u);bad+=check("infinite parameter rejected",!ric_clouds_project_encode(bytes,sizeof bytes,&a));
 return bad?1:0;
}
