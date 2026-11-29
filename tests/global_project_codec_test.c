#include <stdio.h>
#include <string.h>
#include "../firmware/src/global_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
int main(void)
{
 ric_global_project_state_t a,b,old;uint8_t bytes[RIC_GLOBAL_PROJECT_CODEC_SIZE];int bad=0;
 memset(&a,0,sizeof a);memcpy(a.name,"AMBIENT 01",10u);a.bpm=123u;a.swing=37u;a.clock=2u;a.tune=-17;a.midi_input=1u;a.midi_route=5u;
 bad+=check("global name, tempo, swing, clock, tuning and MIDI encode",ric_global_project_encode(bytes,sizeof bytes,&a));
 bad+=check("global project state round-trips every field",ric_global_project_decode(bytes,sizeof bytes,&b)&&memcmp(&a,&b,sizeof a)==0);
 old=b;bad+=check("truncated global state rejected atomically",!ric_global_project_decode(bytes,sizeof bytes-1u,&b)&&memcmp(&old,&b,sizeof b)==0);
 bytes[15]=3u;bad+=check("unknown clock source rejected",!ric_global_project_decode(bytes,sizeof bytes,&b)&&memcmp(&old,&b,sizeof b)==0);
 bytes[15]=2u;bytes[19]=6u;bad+=check("unknown MIDI route rejected",!ric_global_project_decode(bytes,sizeof bytes,&b));
 a.name[0]='a';bad+=check("non-canonical lowercase project name rejected",!ric_global_project_encode(bytes,sizeof bytes,&a));
 a.name[0]='A';a.bpm=39u;bad+=check("tempo below 40 BPM rejected",!ric_global_project_encode(bytes,sizeof bytes,&a));
 return bad?1:0;
}
