/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_EFFECTS_PROJECT_CODEC_H
#define RIC_EFFECTS_PROJECT_CODEC_H
#include <stdint.h>
#define RIC_EFFECTS_PROJECT_WORDS 16u
#define RIC_EFFECTS_PROJECT_BYTES (8u + 3u * RIC_EFFECTS_PROJECT_WORDS)
#define RIC_MARBLES_PROJECT_WORDS 10u
#define RIC_MARBLES_PROJECT_BYTES (8u + 3u * RIC_MARBLES_PROJECT_WORDS)
#define RIC_MARBLES_PROJECT_OFFSET RIC_EFFECTS_PROJECT_BYTES
#define RIC_PROJECT_EXTENSION_BYTES (RIC_MARBLES_PROJECT_OFFSET + RIC_MARBLES_PROJECT_BYTES)

/* Independent tagged extensions in the retired FM6 slot. Three base-128 digits
 * preserve every uint16 and prevent the existing FUN10 7-bit check truncating it. */
static inline void ric_project_words_encode(uint8_t *dst, const uint16_t *words,
                                            const uint8_t *tag, unsigned count)
{
    for (unsigned i=0;i<8;++i) dst[i]=tag[i];
    for (unsigned i=0;i<count;++i) {
        uint16_t v=words[i];
        dst[8+3*i]=v&127u;
        dst[9+3*i]=(v>>7)&127u;
        dst[10+3*i]=v>>14;
    }
}
static inline int ric_project_words_decode(const uint8_t *src, uint16_t *words,
                                           const uint8_t *tag, unsigned count)
{
    for (unsigned i=0;i<8;++i) if(src[i]!=tag[i]) return 0;
    for (unsigned i=0;i<count;++i)
        if(src[8+3*i]>127u || src[9+3*i]>127u || src[10+3*i]>3u) return 0;
    for (unsigned i=0;i<count;++i)
        words[i]=(uint16_t)(src[8+3*i] | ((uint16_t)src[9+3*i]<<7) | ((uint16_t)src[10+3*i]<<14));
    return 1;
}
static inline void ric_effects_project_encode(uint8_t *dst, const uint16_t *words)
{
    const uint8_t tag[8] = {'R','I','C','F','X',1,16,0};
    ric_project_words_encode(dst, words, tag, RIC_EFFECTS_PROJECT_WORDS);
}
static inline int ric_effects_project_decode(const uint8_t *src, uint16_t *words)
{
    const uint8_t tag[8] = {'R','I','C','F','X',1,16,0};
    return ric_project_words_decode(src, words, tag, RIC_EFFECTS_PROJECT_WORDS);
}
static inline void ric_marbles_project_encode(uint8_t *dst, const uint16_t *words)
{
    const uint8_t tag[8] = {'R','I','C','M','B',1,10,0};
    ric_project_words_encode(dst, words, tag, RIC_MARBLES_PROJECT_WORDS);
}
static inline int ric_marbles_project_decode(const uint8_t *src, uint16_t *words)
{
    const uint8_t tag[8] = {'R','I','C','M','B',1,10,0};
    return ric_project_words_decode(src, words, tag, RIC_MARBLES_PROJECT_WORDS);
}
#endif
