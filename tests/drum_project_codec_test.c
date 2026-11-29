#include <stdio.h>
#include <string.h>
#include "../firmware/src/drum_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
static int same(const ric_drum_project_state_t*a,const ric_drum_project_state_t*b)
{return memcmp(a,b,sizeof *a)==0;}
int main(void)
{
 ric_drum_project_state_t a,b,old;uint8_t bytes[RIC_DRUM_PROJECT_CODEC_SIZE];unsigned i,j;int bad=0;
 memset(&a,0,sizeof a);a.engine_params[0]=11;a.engine_params[1]=64;a.engine_params[2]=70;
 a.engine_params[3]=56;a.engine_params[4]=64;a.engine_params[5]=100;a.engine_params[6]=1;a.engine_params[7]=127;
 for(i=0;i<8;i++)a.lane_level[i]=(uint8_t)(40+i*10);
 for(i=0;i<64;i++){
  a.step[i].n=(uint8_t)(i%5);a.step[i].time=(uint8_t)(i%3);a.step[i].flags=(uint8_t)(i*7);
  a.step[i].velocity=(uint8_t)(i*2);a.step[i].hit=(uint8_t)(i*13);
  a.step[i].accent=(uint8_t)(a.step[i].hit&((i&1)?0x55:0xaa));
  a.step[i].probability=(uint8_t)(i%113);
  for(j=0;j<4;j++)a.step[i].note[j]=(uint8_t)((i*4+j)%128);
 }
 bad+=check("full eight-lane kit and 64-step pattern encode",ric_drum_project_encode(bytes,sizeof bytes,&a));
 memset(&b,0,sizeof b);
 bad+=check("all kit, lane levels and step fields round-trip",ric_drum_project_decode(bytes,sizeof bytes,&b)&&same(&a,&b));
 old=b;
 bad+=check("truncated drum section rejected atomically",!ric_drum_project_decode(bytes,sizeof bytes-1,&b)&&same(&old,&b));
 a.engine_params[0]=12;bad+=check("unknown kit rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));a.engine_params[0]=11;
 a.engine_params[6]=2;bad+=check("invalid kick mode rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));a.engine_params[6]=1;
 a.lane_level[3]=128;bad+=check("out-of-range lane level rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));a.lane_level[3]=70;
 a.step[7].n=5;bad+=check("more than four step notes rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));a.step[7].n=2;
 a.step[8].time=3;bad+=check("unknown step time rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));a.step[8].time=2;
 a.step[9].probability=113;bad+=check("unknown probability/condition rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));a.step[9].probability=9;
 a.step[10].accent=(uint8_t)(a.step[10].hit^0xff);bad+=check("accent bits outside hit mask rejected",!ric_drum_project_encode(bytes,sizeof bytes,&a));
 return bad?1:0;
}
