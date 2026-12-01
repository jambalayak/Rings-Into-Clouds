/* SPDX-License-Identifier: GPL-3.0-only
 * Whole-project staging codec: eight validated sections inside the RIC envelope.
 * This is a standalone serialization layer, not wired to live project.c. */
#ifndef RIC_PROJECT_BUNDLE_H
#define RIC_PROJECT_BUNDLE_H
#include <stdint.h>
#include <stddef.h>
#include "project_native.h"
#include "project_sections.h"
#include "rings_project_codec.h"
#include "marbles_project_codec.h"
#include "clouds_project_codec.h"
#include "drum_project_codec.h"
#include "global_project_codec.h"
#include "song_chain_project_codec.h"
#include "sequence_project_codec.h"
#include "motion_project_codec.h"
#define RIC_PROJECT_BUNDLE_PAYLOAD_SIZE (64u + RIC_RINGS_PROJECT_CODEC_SIZE + RIC_MARBLES_PROJECT_CODEC_SIZE + RIC_CLOUDS_PROJECT_CODEC_SIZE + RIC_DRUM_PROJECT_CODEC_SIZE + RIC_GLOBAL_PROJECT_CODEC_SIZE + RIC_SONG_CHAIN_PROJECT_CODEC_SIZE + RIC_SEQUENCE_PROJECT_CODEC_SIZE + RIC_MOTION_PROJECT_CODEC_SIZE)
#define RIC_PROJECT_BUNDLE_SIZE (RIC_PROJECT_HEADER_SIZE + RIC_PROJECT_BUNDLE_PAYLOAD_SIZE)
typedef struct {
    ric_rings_project_state_t rings;
    marbles_control_t marbles_control;
    marbles_engine_t marbles_engine;
    ric_clouds_project_state_t clouds;
    ric_drum_project_state_t drums;
    ric_global_project_state_t global;
    ric_song_chain_state_t song;
    ric_sequence_project_state_t sequence;
    ric_motion_project_state_t motion;
} ric_project_bundle_state_t;
static inline void ric_project_bundle_section(uint8_t *p,uint16_t id,uint32_t n)
{
    ric_project_put16(p,id);ric_project_put16(p+2,RIC_SECTION_VERSION);ric_project_put32(p+4,n);
}
static inline int ric_project_bundle_encode(uint8_t *out,size_t cap,const ric_project_bundle_state_t *s,size_t *written)
{
    uint8_t payload[RIC_PROJECT_BUNDLE_PAYLOAD_SIZE];size_t o=0;
    if(!out||!s||!written||cap<RIC_PROJECT_BUNDLE_SIZE)return 0;
#define RIC_BUNDLE_SECTION(ID,SIZE,ENCODE) do { \
    ric_project_bundle_section(payload+o,(ID),(SIZE));o+=RIC_SECTION_HEADER_SIZE; \
    if(!(ENCODE)){return 0;} o+=(SIZE); \
} while(0)
    RIC_BUNDLE_SECTION(1u,RIC_RINGS_PROJECT_CODEC_SIZE,ric_rings_project_encode(payload+o,sizeof payload-o,&s->rings));
    RIC_BUNDLE_SECTION(2u,RIC_MARBLES_PROJECT_CODEC_SIZE,ric_marbles_project_encode(payload+o,sizeof payload-o,&s->marbles_control,&s->marbles_engine));
    RIC_BUNDLE_SECTION(3u,RIC_CLOUDS_PROJECT_CODEC_SIZE,ric_clouds_project_encode(payload+o,sizeof payload-o,&s->clouds));
    RIC_BUNDLE_SECTION(4u,RIC_DRUM_PROJECT_CODEC_SIZE,ric_drum_project_encode(payload+o,sizeof payload-o,&s->drums));
    RIC_BUNDLE_SECTION(5u,RIC_GLOBAL_PROJECT_CODEC_SIZE,ric_global_project_encode(payload+o,sizeof payload-o,&s->global));
    RIC_BUNDLE_SECTION(6u,RIC_SONG_CHAIN_PROJECT_CODEC_SIZE,ric_song_chain_encode(payload+o,sizeof payload-o,&s->song,&(size_t){0}));
    RIC_BUNDLE_SECTION(7u,RIC_SEQUENCE_PROJECT_CODEC_SIZE,ric_sequence_project_encode(payload+o,sizeof payload-o,&s->sequence));
    RIC_BUNDLE_SECTION(8u,RIC_MOTION_PROJECT_CODEC_SIZE,ric_motion_project_encode(payload+o,sizeof payload-o,&s->motion));
#undef RIC_BUNDLE_SECTION
    if(o!=sizeof payload)return 0;
    return ric_project_pack(out,cap,payload,sizeof payload,written);
}
/* Zero-copy workspace decoder. The envelope CRC and all section structure
 * are validated before section decoders write into disposable caller state.
 * On failure `s` may be partially modified and must be discarded. */
static inline int ric_project_bundle_decode_view(const uint8_t *in,size_t n,
                                                  ric_project_bundle_state_t *s)
{
    const uint8_t *payload;
    size_t payload_size=0;
    ric_project_section_view_t v[RIC_SECTION_COUNT];
    if(!s||!ric_project_unpack_view(in,n,&payload,&payload_size)||
       !ric_project_sections_validate(payload,payload_size,v))return 0;
    if(v[0].size!=RIC_RINGS_PROJECT_CODEC_SIZE||v[1].size!=RIC_MARBLES_PROJECT_CODEC_SIZE||
       v[2].size!=RIC_CLOUDS_PROJECT_CODEC_SIZE||v[3].size!=RIC_DRUM_PROJECT_CODEC_SIZE||
       v[4].size!=RIC_GLOBAL_PROJECT_CODEC_SIZE||v[5].size!=RIC_SONG_CHAIN_PROJECT_CODEC_SIZE||
       v[6].size!=RIC_SEQUENCE_PROJECT_CODEC_SIZE||v[7].size!=RIC_MOTION_PROJECT_CODEC_SIZE)return 0;
    return ric_rings_project_decode(v[0].data,v[0].size,&s->rings)&&
       ric_marbles_project_decode(v[1].data,v[1].size,&s->marbles_control,&s->marbles_engine)&&
       ric_clouds_project_decode(v[2].data,v[2].size,&s->clouds)&&
       ric_drum_project_decode(v[3].data,v[3].size,&s->drums)&&
       ric_global_project_decode(v[4].data,v[4].size,&s->global)&&
       ric_song_chain_decode(v[5].data,v[5].size,&s->song)&&
       ric_sequence_project_decode(v[6].data,v[6].size,&s->sequence)&&
       ric_motion_project_decode(v[7].data,v[7].size,&s->motion);
}

/* Workspace decoder for callers that own disposable staging state.
 * Unlike ric_project_bundle_decode(), this deliberately does not preserve
 * `s` on failure: the caller must discard it unless this returns 1.
 * Supplying payload scratch avoids the 2,112-byte payload array on the stack;
 * decoding directly into caller-owned state avoids a second bundle-sized
 * local object. Section views remain a small bounded local array.
 */
static inline int ric_project_bundle_decode_scratch(const uint8_t *in,size_t n,
                                                     uint8_t *payload,size_t payload_capacity,
                                                     ric_project_bundle_state_t *s)
{
    size_t payload_size=0;
    ric_project_section_view_t v[RIC_SECTION_COUNT];
    if(!s||!payload||payload_capacity<RIC_PROJECT_BUNDLE_PAYLOAD_SIZE||
       !ric_project_unpack(in,n,payload,payload_capacity,&payload_size)||
       !ric_project_sections_validate(payload,payload_size,v))return 0;
    if(v[0].size!=RIC_RINGS_PROJECT_CODEC_SIZE||v[1].size!=RIC_MARBLES_PROJECT_CODEC_SIZE||
       v[2].size!=RIC_CLOUDS_PROJECT_CODEC_SIZE||v[3].size!=RIC_DRUM_PROJECT_CODEC_SIZE||
       v[4].size!=RIC_GLOBAL_PROJECT_CODEC_SIZE||v[5].size!=RIC_SONG_CHAIN_PROJECT_CODEC_SIZE||
       v[6].size!=RIC_SEQUENCE_PROJECT_CODEC_SIZE||v[7].size!=RIC_MOTION_PROJECT_CODEC_SIZE)return 0;
    return ric_rings_project_decode(v[0].data,v[0].size,&s->rings)&&
       ric_marbles_project_decode(v[1].data,v[1].size,&s->marbles_control,&s->marbles_engine)&&
       ric_clouds_project_decode(v[2].data,v[2].size,&s->clouds)&&
       ric_drum_project_decode(v[3].data,v[3].size,&s->drums)&&
       ric_global_project_decode(v[4].data,v[4].size,&s->global)&&
       ric_song_chain_decode(v[5].data,v[5].size,&s->song)&&
       ric_sequence_project_decode(v[6].data,v[6].size,&s->sequence)&&
       ric_motion_project_decode(v[7].data,v[7].size,&s->motion);
}
static inline int ric_project_bundle_decode(const uint8_t *in,size_t n,ric_project_bundle_state_t *s)
{
    uint8_t payload[RIC_PROJECT_BUNDLE_PAYLOAD_SIZE];size_t payload_size=0;
    ric_project_section_view_t v[RIC_SECTION_COUNT];ric_project_bundle_state_t staged;
    if(!s||!ric_project_unpack(in,n,payload,sizeof payload,&payload_size)||
       !ric_project_sections_validate(payload,payload_size,v))return 0;
    if(v[0].size!=RIC_RINGS_PROJECT_CODEC_SIZE||v[1].size!=RIC_MARBLES_PROJECT_CODEC_SIZE||
       v[2].size!=RIC_CLOUDS_PROJECT_CODEC_SIZE||v[3].size!=RIC_DRUM_PROJECT_CODEC_SIZE||
       v[4].size!=RIC_GLOBAL_PROJECT_CODEC_SIZE||v[5].size!=RIC_SONG_CHAIN_PROJECT_CODEC_SIZE||v[6].size!=RIC_SEQUENCE_PROJECT_CODEC_SIZE||v[7].size!=RIC_MOTION_PROJECT_CODEC_SIZE)return 0;
    if(!ric_rings_project_decode(v[0].data,v[0].size,&staged.rings)||
       !ric_marbles_project_decode(v[1].data,v[1].size,&staged.marbles_control,&staged.marbles_engine)||
       !ric_clouds_project_decode(v[2].data,v[2].size,&staged.clouds)||
       !ric_drum_project_decode(v[3].data,v[3].size,&staged.drums)||
       !ric_global_project_decode(v[4].data,v[4].size,&staged.global)||
       !ric_song_chain_decode(v[5].data,v[5].size,&staged.song)||
       !ric_sequence_project_decode(v[6].data,v[6].size,&staged.sequence)||
       !ric_motion_project_decode(v[7].data,v[7].size,&staged.motion))return 0;
    *s=staged;return 1;
}
#endif
