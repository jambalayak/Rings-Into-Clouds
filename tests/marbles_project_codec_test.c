#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/src/marbles_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
static int same(const ric_marbles_project_state_t *a,const ric_marbles_project_state_t *b)
{
 return memcmp(a->control,b->control,sizeof a->control)==0&&a->bank==b->bank&&
 a->enabled==b->enabled&&a->rng==b->rng&&a->step==b->step&&
 a->memory_count==b->memory_count&&
 memcmp(a->memory_note,b->memory_note,sizeof a->memory_note)==0&&
 memcmp(a->memory_gate,b->memory_gate,sizeof a->memory_gate)==0;
}
int main(void)
{
 ric_marbles_project_state_t a,b,old;uint8_t bytes[RIC_MARBLES_PROJECT_CODEC_SIZE];unsigned i;int bad=0;
 memset(&a,0,sizeof a);a.control[0]=65535u;a.control[1]=43210u;
 a.bank=RIC_MARBLES_BANK_RANDOM;a.enabled=1u;a.rng=0x12345678u;a.step=7u;a.memory_count=32u;
 for(i=0;i<RIC_MARBLES_SEQUENCE_MAX;i++){a.memory_note[i]=(uint8_t)(36u+i);a.memory_gate[i]=(uint8_t)(i&1u);}
 bad+=check("Marbles controls and 32-step generator memory encode",ric_marbles_project_encode(bytes,sizeof bytes,&a));
 memset(&b,0,sizeof b);
 bad+=check("Marbles project state round-trips every encoded field",ric_marbles_project_decode(bytes,sizeof bytes,&b)&&same(&a,&b));
 old=b;
 bad+=check("truncated Marbles state rejected atomically",!ric_marbles_project_decode(bytes,sizeof bytes-1u,&b)&&same(&old,&b));
 bytes[16]=2u;bad+=check("invalid Marbles bank rejected atomically",!ric_marbles_project_decode(bytes,sizeof bytes,&b)&&same(&old,&b));
 bytes[16]=RIC_MARBLES_BANK_RANDOM;bytes[22]=RIC_MARBLES_SEQUENCE_MAX;
 bad+=check("out-of-range Marbles step rejected atomically",!ric_marbles_project_decode(bytes,sizeof bytes,&b)&&same(&old,&b));
 return bad?1:0;
}
