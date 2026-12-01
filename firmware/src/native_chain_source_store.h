/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded, all-sources-before-publish loader for native song-chain slots.
 */
#ifndef RIC_NATIVE_CHAIN_SOURCE_STORE_H
#define RIC_NATIVE_CHAIN_SOURCE_STORE_H
#include <stddef.h>
#include <stdint.h>
#include "native_chain_source.h"
#include "project_slot_store.h"
#include "song_chain_project_codec.h"

typedef int (*ric_native_chain_slot_read_fn)(void *context,uint8_t slot,
                                             uint8_t *dst,size_t capacity);

typedef struct {
    ric_native_chain_slot_read_fn read_slot;
    void *context;
    uint8_t slot;
} ric_native_chain_read_context_t;

static inline int ric_native_chain_read_adapter(void *context,uint8_t *dst,size_t capacity)
{
    ric_native_chain_read_context_t *c=(ric_native_chain_read_context_t *)context;
    return c&&c->read_slot?c->read_slot(c->context,c->slot,dst,capacity):-1;
}

/* Loads each distinct non-silent A-D source once into caller-owned disposable
 * staging. On failure, staging may contain a partial set and MUST be discarded;
 * no live chain cache or arrangement is touched by this function. On success,
 * loaded_mask identifies exactly which staging indices are valid. The caller
 * publishes the complete staged set only after this returns 1.
 *
 * encoded is one RICP envelope scratch buffer. bundle is one disposable decoded
 * bundle state. Neither large object is allocated on this function's stack.
 */
static inline int ric_native_chain_sources_load(const ric_song_chain_state_t *song,
                                                ric_native_chain_source_t staged[4],
                                                ric_project_bundle_state_t *bundle,
                                                uint8_t *encoded,size_t encoded_capacity,
                                                ric_native_chain_slot_read_fn read_slot,
                                                void *context,uint8_t *loaded_mask)
{
    uint8_t needed=0;
    unsigned row,slot;
    ric_native_chain_read_context_t read_context;
    if(!song||!staged||!bundle||!encoded||!read_slot||!loaded_mask||
       encoded_capacity<RIC_PROJECT_BUNDLE_SIZE||
       !ric_song_chain_valid(song)||!song->count)return 0;
    for(row=0;row<song->count;row++) {
        if(song->row[row].rings_slot<4u)
            needed|=(uint8_t)(1u<<song->row[row].rings_slot);
        if(song->row[row].drums_slot<4u)
            needed|=(uint8_t)(1u<<song->row[row].drums_slot);
    }
    read_context.read_slot=read_slot;
    read_context.context=context;
    for(slot=0;slot<4u;slot++) {
        if(!(needed&(uint8_t)(1u<<slot)))continue;
        read_context.slot=(uint8_t)slot;
        if(!ric_project_slot_load_view(bundle,encoded,encoded_capacity,
                                       ric_native_chain_read_adapter,&read_context)||
           !ric_native_chain_source_extract(bundle,&staged[slot]))
            return 0;
    }
    *loaded_mask=needed;
    return 1;
}
#endif
