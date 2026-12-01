#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/src/project_sections.h"
static int check(const char *s,int ok){printf("%s: %s\n",s,ok?"ok":"FAIL");return !ok;}
static size_t add(uint8_t *p,size_t o,uint16_t id,uint16_t v,uint8_t d){
 p[o]=id;p[o+1]=id>>8;p[o+2]=v;p[o+3]=v>>8;p[o+4]=1;p[o+5]=p[o+6]=p[o+7]=0;p[o+8]=d;return o+9;
}
int main(void){
 uint8_t p[128],q[128];ric_project_section_view_t v[RIC_SECTION_COUNT],old[RIC_SECTION_COUNT];size_t n=0;int bad=0;unsigned i;
 for(i=1;i<=8;i++)n=add(p,n,(uint16_t)i,1,(uint8_t)(0x10+i));
 bad+=check("all eight required sections accepted",ric_project_sections_validate(p,n,v)&&v[0].data[0]==0x11&&v[7].data[0]==0x18);
 memcpy(old,v,sizeof v);
 bad+=check("missing section rejected without publishing views",!ric_project_sections_validate(p,n-9,v)&&memcmp(old,v,sizeof v)==0);
 memcpy(q,p,n);{size_t m=add(q,n,1,1,0x77);bad+=check("duplicate known section rejected",!ric_project_sections_validate(q,m,v));}
 memcpy(q,p,n);q[2]=2;bad+=check("unknown section version rejected",!ric_project_sections_validate(q,n,v));
 memcpy(q,p,n);{size_t m=add(q,n,0x8123,1,0x44);bad+=check("unknown optional extension skipped",ric_project_sections_validate(q,m,v));}
 memcpy(q,p,n);{size_t m=add(q,n,0x123,1,0x44);bad+=check("unknown required extension rejected",!ric_project_sections_validate(q,m,v));}
 memcpy(q,p,n);{size_t m=add(q,n,0x8001,1,0x44);bad+=check("known section cannot be optional",!ric_project_sections_validate(q,m,v));}
 memcpy(q,p,n);q[4]=0xff;q[5]=q[6]=0xff;q[7]=0x7f;bad+=check("oversized length rejected",!ric_project_sections_validate(q,n,v));
 bad+=check("truncated header rejected",!ric_project_sections_validate(p,n-1,v));
 return bad?1:0;
}
