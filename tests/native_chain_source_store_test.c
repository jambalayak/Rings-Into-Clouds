/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "../firmware/src/native_chain_runtime_adapter.h"

static int accept_motion(uint8_t owner,uint8_t param,int8_t value,void *context)
{
    (void)param;(void)value;(void)context;
    return owner==PROJ_TRACK_RINGS||owner==PROJ_TRACK_DRUMS ? 1 : -1;
}

static uint8_t slot_bytes[4][RIC_PROJECT_BUNDLE_SIZE];
static uint8_t slot_present[4];
static unsigned reads[4];

static int read_slot(void *context,uint8_t slot,uint8_t *dst,size_t capacity)
{
    (void)context;
    if(slot>=4u||!slot_present[slot]||capacity<RIC_PROJECT_BUNDLE_SIZE)return -1;
    reads[slot]++;
    memcpy(dst,slot_bytes[slot],RIC_PROJECT_BUNDLE_SIZE);
    return (int)RIC_PROJECT_BUNDLE_SIZE;
}

static void make_slot(unsigned slot)
{
    ric_project_bundle_state_t s;
    size_t written=0;
    memset(&s,0,sizeof s);
    s.rings.polyphony=1u;
    marbles_control_init(&s.marbles_control);
    marbles_engine_init(&s.marbles_engine,0x12340000u+slot);
    s.clouds.mode=0u;s.clouds.quality=0u;
    s.global.bpm=120u;
    s.sequence.rings=(ric_sequence_timing_t){16,2,0,64,1,0};
    s.sequence.drums=(ric_sequence_timing_t){16,2,0,64,1,0};
    s.sequence.rings_step[63].note[0]=(uint8_t)(50u+slot);
    s.sequence.rings_step[63].n=1u;
    s.sequence.rings_step[63].velocity=100u;
    s.drums.step[63].note[0]=(uint8_t)(36u+slot);
    s.drums.step[63].n=1u;
    s.drums.step[63].velocity=100u;
    assert(ric_project_bundle_encode(slot_bytes[slot],sizeof slot_bytes[slot],&s,&written));
    assert(written==RIC_PROJECT_BUNDLE_SIZE);
    slot_present[slot]=1u;
}

int main(void)
{
    ric_song_chain_state_t song={0};
    ric_native_chain_source_t staged[4],published[4];
    ric_project_bundle_state_t bundle;
    uint8_t encoded[RIC_PROJECT_BUNDLE_SIZE],loaded=0xA5u;
    uint8_t runtime_count=0xA5u;
    chain_live_row_t runtime_rows[RIC_SONG_CHAIN_ROWS];
    unsigned i;
    (void)trk;
    memset(reads,0,sizeof reads);
    memset(slot_present,0,sizeof slot_present);
    for(i=0;i<4u;i++)make_slot(i);
    song.count=3u;
    song.row[0]=(ric_song_chain_row_t){0u,1u,1u};
    song.row[1]=(ric_song_chain_row_t){0u,3u,2u}; /* duplicate source A */
    song.row[2]=(ric_song_chain_row_t){4u,2u,1u}; /* silent Rings lane */

    memset(staged,0,sizeof staged);
    memset(published,0x5A,sizeof published);
    assert(ric_native_chain_sources_load(&song,staged,&bundle,encoded,sizeof encoded,
                                         read_slot,0,&loaded));
    assert(loaded==0x0Fu);
    for(i=0;i<4u;i++)assert(reads[i]==1u);
    assert(staged[0].rings_step[63].note[0]==50u);
    assert(staged[3].rings_step[63].note[0]==53u);
    assert(staged[2].drums_step[63].note[0]==38u);
    assert(((uint8_t *)published)[0]==0x5Au); /* loader never publishes live cache */

    /* Combined loader + all-source preflight + arrangement conversion publishes
     * its outputs only after every referenced native slot has passed. */
    memset(reads,0,sizeof reads);
    memset(runtime_rows,0x5A,sizeof runtime_rows);
    runtime_count=0xA5u;loaded=0xA5u;
    assert(ric_native_chain_sources_prepare(&song,staged,&bundle,encoded,sizeof encoded,
                                            read_slot,0,accept_motion,0,
                                            &runtime_count,runtime_rows,&loaded));
    assert(loaded==0x0Fu&&runtime_count==3u);
    assert(runtime_rows[0].slot[0]==0u&&runtime_rows[0].slot[1]==1u);
    assert(runtime_rows[1].slot[0]==0u&&runtime_rows[1].slot[1]==3u&&runtime_rows[1].repeat==2u);
    assert(runtime_rows[2].slot[0]==4u&&runtime_rows[2].slot[1]==2u);

    /* A missing final source fails after earlier slots stage; caller must discard
     * staging and leave the separately published cache untouched. */
    memset(reads,0,sizeof reads);
    slot_present[3]=0u;
    memset(staged,0x33,sizeof staged);
    memset(published,0x5A,sizeof published);
    loaded=0xA5u;
    assert(!ric_native_chain_sources_load(&song,staged,&bundle,encoded,sizeof encoded,
                                          read_slot,0,&loaded));
    assert(reads[0]==1u&&reads[1]==1u&&reads[2]==1u&&reads[3]==0u);
    assert(loaded==0xA5u);
    assert(((uint8_t *)published)[0]==0x5Au);

    /* The combined preparation API must also leave all publication outputs
     * untouched when a later source is unavailable. */
    memset(runtime_rows,0x6B,sizeof runtime_rows);
    runtime_count=0xA5u;loaded=0xA5u;
    assert(!ric_native_chain_sources_prepare(&song,staged,&bundle,encoded,sizeof encoded,
                                             read_slot,0,accept_motion,0,
                                             &runtime_count,runtime_rows,&loaded));
    assert(runtime_count==0xA5u&&loaded==0xA5u);
    for(i=0;i<sizeof runtime_rows;i++)
        assert(((uint8_t *)runtime_rows)[i]==0x6Bu);

    /* An all-silent arrangement needs no flash reads. */
    memset(reads,0,sizeof reads);
    song.count=1u;
    song.row[0]=(ric_song_chain_row_t){4u,4u,1u};
    loaded=0xA5u;
    assert(ric_native_chain_sources_load(&song,staged,&bundle,encoded,sizeof encoded,
                                         read_slot,0,&loaded));
    assert(loaded==0u);
    for(i=0;i<4u;i++)assert(reads[i]==0u);
    return 0;
}
