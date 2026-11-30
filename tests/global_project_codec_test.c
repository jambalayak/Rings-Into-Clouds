#include <stdio.h>
#include <string.h>
#include "../firmware/src/global_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
int main(void){ric_global_project_state_t a,b,old;uint8_t bytes[RIC_GLOBAL_PROJECT_CODEC_SIZE];int bad=0;
 memset(&a,0,sizeof a);memcpy(a.name,"RIC SONG 01",11u);a.bpm=128u;a.swing=37u;a.clock=2u;a.tune=-12;a.midi_route=5u;a.track_channel[0]=3u;a.track_channel[1]=17u;
 bad+=check("global metadata and active clock/routing settings encode",ric_global_project_encode(bytes,sizeof bytes,&a));
 memset(&b,0,sizeof b);bad+=check("global project fields round-trip",ric_global_project_decode(bytes,sizeof bytes,&b)&&memcmp(&a,&b,sizeof a)==0);old=b;
 bad+=check("truncated global section rejected atomically",!ric_global_project_decode(bytes,sizeof bytes-1u,&b)&&memcmp(&old,&b,sizeof b)==0);
 bytes[15]=3u;bad+=check("unknown clock source rejected",!ric_global_project_decode(bytes,sizeof bytes,&b));
 bytes[15]=2u;bytes[18]=6u;bad+=check("unknown MIDI routing rejected",!ric_global_project_decode(bytes,sizeof bytes,&b));
 bytes[18]=5u;bytes[0]='r';bad+=check("lowercase project name rejected",!ric_global_project_decode(bytes,sizeof bytes,&b));
 bytes[0]='R';bytes[12]=39u;bytes[13]=0u;bad+=check("tempo below global minimum rejected",!ric_global_project_decode(bytes,sizeof bytes,&b)); bytes[12]=128u;bytes[13]=0u;bytes[19]=18u;bad+=check("invalid Rings MIDI channel rejected",!ric_global_project_decode(bytes,sizeof bytes,&b)); bytes[19]=3u;bytes[20]=18u;bad+=check("invalid Drums MIDI channel rejected",!ric_global_project_decode(bytes,sizeof bytes,&b)); bytes[20]=17u;bytes[21]=1u;bad+=check("nonzero Global reserved byte rejected",!ric_global_project_decode(bytes,sizeof bytes,&b));return bad?1:0;}
