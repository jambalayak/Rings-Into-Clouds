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
int main(){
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
