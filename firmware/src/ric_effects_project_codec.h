/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_EFFECTS_PROJECT_CODEC_H
#define RIC_EFFECTS_PROJECT_CODEC_H
#include <stdint.h>
#define RIC_EFFECTS_PROJECT_WORDS 16u
#define RIC_EFFECTS_PROJECT_BYTES (8u + 3u * RIC_EFFECTS_PROJECT_WORDS)
/* Every stored byte is <=127. Three base-128 digits preserve each uint16.
 * The tag is deliberately longer than a single legacy patch field. */
static inline void ric_effects_project_encode(uint8_t *dst, const uint16_t *words)
{
    const uint8_t tag[8] = {'R','I','C','F','X',1,16,0};
    for (unsigned i=0;i<8;++i) dst[i]=tag[i];
    for (unsigned i=0;i<RIC_EFFECTS_PROJECT_WORDS;++i) {
        uint16_t v=words[i];
        dst[8+3*i]=v&127u;
        dst[9+3*i]=(v>>7)&127u;
        dst[10+3*i]=v>>14;
    }
}
static inline int ric_effects_project_decode(const uint8_t *src, uint16_t *words)
{
    const uint8_t tag[8] = {'R','I','C','F','X',1,16,0};
    for (unsigned i=0;i<8;++i) if(src[i]!=tag[i]) return 0;
    for (unsigned i=0;i<RIC_EFFECTS_PROJECT_WORDS;++i)
        if(src[8+3*i]>127u || src[9+3*i]>127u || src[10+3*i]>3u) return 0;
    for (unsigned i=0;i<RIC_EFFECTS_PROJECT_WORDS;++i)
        words[i]=(uint16_t)(src[8+3*i] | ((uint16_t)src[9+3*i]<<7) | ((uint16_t)src[10+3*i]<<14));
    return 1;
}
#endif
