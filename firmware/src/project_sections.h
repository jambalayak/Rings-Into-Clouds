#ifndef RIC_PROJECT_SECTIONS_H
#define RIC_PROJECT_SECTIONS_H
#include <stdint.h>
#include <stddef.h>
#define RIC_SECTION_COUNT 8u
#define RIC_SECTION_HEADER_SIZE 8u
#define RIC_SECTION_OPTIONAL 0x8000u
#define RIC_SECTION_VERSION 1u
typedef struct { const uint8_t *data; uint32_t size; } ric_project_section_view_t;
static inline uint16_t ric_section_get16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static inline uint32_t ric_section_get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24); }
/* Required section IDs 1..8: Rings, Marbles, Clouds, Drums, Global, Song, Sequencing, Motion. */
static inline int ric_project_sections_validate(const uint8_t *p, size_t n, ric_project_section_view_t out[RIC_SECTION_COUNT])
{
    ric_project_section_view_t staged[RIC_SECTION_COUNT];
    uint8_t seen[RIC_SECTION_COUNT]={0,0,0,0,0,0,0,0};
    size_t off=0; uint32_t i;
    if (!p || !out || !n) return 0;
    for(i=0;i<RIC_SECTION_COUNT;i++){staged[i].data=(const uint8_t *)0;staged[i].size=0;}
    while(off<n){
        uint16_t raw,version,id; uint32_t len; int index;
        if(n-off<RIC_SECTION_HEADER_SIZE)return 0;
        raw=ric_section_get16(p+off); version=ric_section_get16(p+off+2);
        len=ric_section_get32(p+off+4); off+=RIC_SECTION_HEADER_SIZE;
        if(!len || (size_t)len>n-off)return 0;
        if(raw & RIC_SECTION_OPTIONAL){
            id=(uint16_t)(raw & (uint16_t)~RIC_SECTION_OPTIONAL);
            if(id>=1u && id<=8u)return 0;
            off+=len; continue;
        }
        id=raw;
        if(id<1u || id>8u)return 0;
        index=(int)(id-1u);
        if(version!=RIC_SECTION_VERSION || seen[index])return 0;
        seen[index]=1u; staged[index].data=p+off; staged[index].size=len; off+=len;
    }
    for(i=0;i<RIC_SECTION_COUNT;i++)if(!seen[i])return 0;
    for(i=0;i<RIC_SECTION_COUNT;i++)out[i]=staged[i];
    return 1;
}
#endif
