#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/src/marbles_project_codec.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
int main(void){
 marbles_control_t c,d,oldc;marbles_engine_t e,f,olde;uint8_t b[RIC_MARBLES_PROJECT_CODEC_SIZE];int bad=0;unsigned i;
 marbles_control_init(&c);marbles_engine_init(&e,0x12345678u);
 c.value[MARBLES_RANDOM_T]=65535u;c.value[MARBLES_CLOCK_STEPS]=43210u;c.bank=MARBLES_BANK_RANDOM;c.enabled=1u;
 e.step=7u;e.memory_count=32u;
 for(i=0;i<32;i++){e.memory_note[i]=(uint8_t)(36u+i);e.memory_gate[i]=(uint8_t)(i&1u);}
 bad+=check("Marbles controls and 32-step generator memory encode",ric_marbles_project_encode(b,sizeof b,&c,&e));
 marbles_control_init(&d);marbles_engine_init(&f,1u);
 bad+=check("Marbles project state round-trips every encoded field",ric_marbles_project_decode(b,sizeof b,&d,&f)&&memcmp(&c,&d,sizeof c)==0&&memcmp(&e,&f,sizeof e)==0);
 oldc=d;olde=f;
 bad+=check("truncated Marbles state rejected atomically",!ric_marbles_project_decode(b,sizeof b-1u,&d,&f)&&memcmp(&oldc,&d,sizeof d)==0&&memcmp(&olde,&f,sizeof f)==0);
 b[16]=2u;bad+=check("invalid Marbles bank rejected atomically",!ric_marbles_project_decode(b,sizeof b,&d,&f)&&memcmp(&oldc,&d,sizeof d)==0&&memcmp(&olde,&f,sizeof f)==0);
 b[16]=MARBLES_BANK_RANDOM;b[22]=32u;
 bad+=check("out-of-range Marbles step rejected",!ric_marbles_project_decode(b,sizeof b,&d,&f));
 return bad?1:0;
}
