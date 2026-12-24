#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "firmware/src/rings_rate_adapter.h"
static std::vector<float> convert(uint8_t dir,const std::vector<float>&in,const std::vector<uint32_t>&blocks){
 ric_rate_converter_t s;ric_rate_converter_init(&s,dir);std::vector<float>out;size_t pos=0,bi=0;
 while(pos<in.size()){uint32_t n=blocks[bi++%blocks.size()];if(n>in.size()-pos)n=(uint32_t)(in.size()-pos);
  for(uint32_t i=0;i<n;i++){float a[2],b[2];uint32_t k=ric_rate_converter_push(&s,in[pos+i],in[pos+i],a,b);for(uint32_t j=0;j<k;j++){assert(std::isfinite(a[j]));out.push_back(a[j]);}}
  pos+=n;}return out;
}
static double rms(const std::vector<float>&v,size_t skip){double p=0;size_t n=0;for(size_t i=skip;i<v.size();++i){p+=v[i]*v[i];++n;}return std::sqrt(p/n);}
static void test_zero_fast_paths_match_full_fir() {
 ric_rate_mono_up_converter_t up_ref = {}, up_fast = {};
 ric_rate_mono_up_converter_init(&up_ref);
 ric_rate_mono_up_converter_init(&up_fast);
 uint8_t up_silence = 0u;
 for(uint32_t i=0u;i<160u;++i){
  const float sample = i == 0u ? 0.75f : 0.0f;
  float a[2],b[2];
  const uint32_t an = ric_rate_mono_up_converter_push(&up_ref,sample,a);
  uint32_t bn;
  if(sample != 0.0f){bn=ric_rate_mono_up_converter_push(&up_fast,sample,b);up_silence=RIC_RATE_UP_TAPS;}
  else if(up_silence){bn=ric_rate_mono_up_converter_push(&up_fast,0.0f,b);--up_silence;}
  else bn=ric_rate_mono_up_converter_push_zero(&up_fast,b);
  assert(an==bn);
  for(uint32_t j=0u;j<an;++j)assert(a[j]==b[j]);
 }
 assert(up_ref.phase==up_fast.phase&&up_ref.write==up_fast.write);
 for(uint32_t i=0u;i<RIC_RATE_UP_TAPS;++i)assert(up_ref.history[i]==up_fast.history[i]);

 ric_rate_converter_t down_ref = {}, down_fast = {};
 ric_rate_converter_init(&down_ref,1u);ric_rate_converter_init(&down_fast,1u);
 down_ref.phase=down_fast.phase=RIC_RATE_DOWN_M-1u;
 uint8_t down_silence=0u;
 for(uint32_t i=0u;i<200u;++i){
  const float left=i==0u?0.5f:0.0f,right=i==0u?-0.25f:0.0f;
  float ar[2],br[2],al[2],bl[2];
  const uint32_t an=ric_rate_converter_push(&down_ref,left,right,ar,al);
  uint32_t bn;
  if(left!=0.0f||right!=0.0f){down_silence=RIC_RATE_DOWN_TAPS;bn=ric_rate_converter_push(&down_fast,left,right,br,bl);}
  else if(down_silence){bn=ric_rate_converter_push(&down_fast,0.0f,0.0f,br,bl);--down_silence;}
  else bn=ric_rate_converter_push_zero(&down_fast,br,bl);
  assert(an==bn);
  for(uint32_t j=0u;j<an;++j){assert(ar[j]==br[j]);assert(al[j]==bl[j]);}
 }
 assert(down_ref.phase==down_fast.phase&&down_ref.write==down_fast.write);
 assert(down_ref.input_frames==down_fast.input_frames&&down_ref.output_frames==down_fast.output_frames);
 for(uint32_t c=0u;c<2u;++c)for(uint32_t i=0u;i<RIC_RATE_HISTORY_TAPS;++i)
  assert(down_ref.history[c][i]==down_fast.history[c][i]);

 /* Starting from a clean zero history, skipping arbitrary silent time leaves
  * the same future impulse response even though the ring cursor stays fixed. */
 ric_rate_converter_init(&down_ref,1u);ric_rate_converter_init(&down_fast,1u);
 down_ref.phase=down_fast.phase=RIC_RATE_DOWN_M-1u;
 for(uint32_t i=0u;i<200u;++i){float ar[2],al[2],br[2],bl[2];
  const uint32_t an=ric_rate_converter_push(&down_ref,0.0f,0.0f,ar,al);
  const uint32_t bn=ric_rate_converter_push_zero(&down_fast,br,bl);
  assert(an==bn);
 }
 {float ar[2],al[2],br[2],bl[2];
  const uint32_t an=ric_rate_converter_push(&down_ref,0.5f,-0.25f,ar,al);
  const uint32_t bn=ric_rate_converter_push(&down_fast,0.5f,-0.25f,br,bl);
  assert(an==bn);for(uint32_t j=0u;j<an;++j){assert(ar[j]==br[j]);assert(al[j]==bl[j]);}
 }
}
int main(){
 test_zero_fast_paths_match_full_fir();
 ric_rate_mono_converter_t generic_up = {};
 ric_rate_mono_up_converter_t compact_up = {};
 ric_rate_mono_converter_init(&generic_up, 0u);
 ric_rate_mono_up_converter_init(&compact_up);
 for(uint32_t i=0u;i<12000u;++i){
  const float sample=0.37f*std::sin(0.017f*i)+0.11f*std::cos(0.0031f*i);
  float generic_out[2],compact_out[2];
  const uint32_t gn=ric_rate_mono_converter_push(&generic_up,sample,generic_out);
  const uint32_t cn=ric_rate_mono_up_converter_push(&compact_up,sample,compact_out);
  assert(gn==cn);
  for(uint32_t j=0u;j<gn;++j)assert(std::fabs(generic_out[j]-compact_out[j])<1e-7f);
 }
 assert(generic_up.phase==compact_up.phase&&generic_up.write==compact_up.write);
 assert(sizeof(ric_rate_mono_up_converter_t)==sizeof(float)*RIC_RATE_UP_TAPS+sizeof(uint32_t)*2u);
 std::vector<float>a(125u,0.25f);auto up=convert(0,a,{1u,7u,32u,3u});assert(up.size()==136u);assert(std::fabs(up.back()-0.25f)<0.002f);
 std::vector<float>b(136u,0.125f);auto down=convert(1,b,{24u,1u,9u});assert(down.size()==125u);assert(std::fabs(down.back()-0.125f)<0.002f);
 std::vector<float>sine(12000u);for(size_t i=0;i<sine.size();++i)sine[i]=0.5f*std::sin(2.0*3.141592653589793*1000.0*i/(24000000.0/544.0));
 auto whole=convert(0,sine,{128u});auto fragmented=convert(0,sine,{1u,2u,31u,7u,24u,3u,19u});assert(whole.size()==fragmented.size());
 for(size_t i=0;i<whole.size();++i)assert(std::fabs(whole[i]-fragmented[i])<1e-7f);
 assert(rms(whole,100u)>0.34&&rms(whole,100u)<0.37);
 std::vector<float>pass(48000u),stop(48000u);
 for(size_t i=0;i<pass.size();++i){pass[i]=0.5f*std::sin(2.0*3.141592653589793*1000.0*i/48000.0);stop[i]=0.5f*std::sin(2.0*3.141592653589793*23000.0*i/48000.0);}
 auto passout=convert(1,pass,{17u,128u,3u,41u});auto stopout=convert(1,stop,{17u,128u,3u,41u});
 assert(rms(passout,100u)>0.34&&rms(passout,100u)<0.37);assert(rms(stopout,100u)<0.0001);
 assert(ric_rate_event_frame(125u,0u)==149u);assert(ric_rate_event_frame(250u,0u)==285u);assert(ric_rate_event_frame(136u,1u)==169u);
 uint64_t prev=0;for(uint64_t i=0;i<10000u;i++){uint64_t now=ric_rate_event_frame(i,0u);assert(now>prev||i==0u);prev=now;}
 uint32_t remain=100u,total=0u;while(remain){uint32_t n=ric_rate_part_chunk(remain);assert(n<=24u);total+=n;remain-=n;}assert(total==100u);
 float il[RIC_RATE_MAX_INPUT_BLOCK]={0},ir[RIC_RATE_MAX_INPUT_BLOCK]={0},ol[RIC_RATE_MAX_OUTPUT_BLOCK],orr[RIC_RATE_MAX_OUTPUT_BLOCK];ric_rate_converter_t s;ric_rate_converter_init(&s,0u);
 assert(ric_rate_convert_block(&s,il,ir,128u,ol,orr,RIC_RATE_MAX_OUTPUT_BLOCK)>=0);
 assert(ric_rate_convert_block(&s,il,ir,129u,ol,orr,RIC_RATE_MAX_OUTPUT_BLOCK)==-1);
 std::puts("Rings rate adapter: exact 136:125 counts, DC, passband, 23 kHz alias rejection, block continuity, event mapping and 24-frame chunk bounds passed.");
}
