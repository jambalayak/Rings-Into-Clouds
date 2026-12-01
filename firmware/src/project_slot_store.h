/* SPDX-License-Identifier: GPL-3.0-only
 * Native project-slot validation boundary.
 *
 * The flash object layer guarantees A/B atomicity and its own CRC. This
 * wrapper adds the RICP envelope and complete eight-section schema checks.
 * Callers own the staging buffer so no large project object is placed on the
 * audio stack.
 *
 * This is a native-format seam; project.c save/load/autosave/boot and the
 * song-chain source-slot loader must use it before native persistence is live.
 */
#ifndef RIC_PROJECT_SLOT_STORE_H
#define RIC_PROJECT_SLOT_STORE_H
#include <stddef.h>
#include <stdint.h>
#include "project_bundle.h"

typedef int (*ric_project_slot_read_fn)(void *context, uint8_t *dst, size_t capacity);
typedef int (*ric_project_slot_write_fn)(void *context, const uint8_t *src, size_t size);

/* Returns 1 only for one exact, fully validated native bundle. The destination
 * is unchanged for empty, legacy, truncated, corrupt or unknown-schema slots. */
static inline int ric_project_slot_load(ric_project_bundle_state_t *state,
                                        uint8_t *staging, size_t capacity,
                                        ric_project_slot_read_fn read_slot,
                                        void *context)
{
    int n;
    if (!state || !staging || capacity < RIC_PROJECT_BUNDLE_SIZE || !read_slot)
        return 0;
    n = read_slot(context, staging, capacity);
    if (n != (int)RIC_PROJECT_BUNDLE_SIZE)
        return 0;
    return ric_project_bundle_decode(staging, (size_t)n, state);
}

/* Smallest staging variant: one exact-size encoded envelope plus caller-owned
 * disposable decoded state. Section payload is viewed in-place after CRC validation. */
static inline int ric_project_slot_load_view(ric_project_bundle_state_t *state,
                                             uint8_t *encoded,size_t encoded_capacity,
                                             ric_project_slot_read_fn read_slot,
                                             void *context)
{
    int n;
    if(!state||!encoded||encoded_capacity<RIC_PROJECT_BUNDLE_SIZE||!read_slot)return 0;
    n=read_slot(context,encoded,encoded_capacity);
    if(n!=(int)RIC_PROJECT_BUNDLE_SIZE)return 0;
    return ric_project_bundle_decode_view(encoded,(size_t)n,state);
}

/* Lower-stack variant for synchronous main-loop staging. Both encoded and
 * payload buffers are caller-owned; state is disposable and may be partially
 * overwritten on failure. Never publish it unless this returns 1. */
static inline int ric_project_slot_load_scratch(ric_project_bundle_state_t *state,
                                                uint8_t *encoded,size_t encoded_capacity,
                                                uint8_t *payload,size_t payload_capacity,
                                                ric_project_slot_read_fn read_slot,
                                                void *context)
{
    int n;
    if(!state||!encoded||!payload||encoded_capacity<RIC_PROJECT_BUNDLE_SIZE||
       payload_capacity<RIC_PROJECT_BUNDLE_PAYLOAD_SIZE||!read_slot)return 0;
    n=read_slot(context,encoded,encoded_capacity);
    if(n!=(int)RIC_PROJECT_BUNDLE_SIZE)return 0;
    return ric_project_bundle_decode_scratch(encoded,(size_t)n,payload,payload_capacity,state);
}

/* Encode and validate before asking the A/B store to commit. */
static inline int ric_project_slot_save(const ric_project_bundle_state_t *state,
                                        uint8_t *staging, size_t capacity,
                                        ric_project_slot_write_fn write_slot,
                                        void *context)
{
    size_t written = 0;
    if (!state || !staging || capacity < RIC_PROJECT_BUNDLE_SIZE || !write_slot)
        return 0;
    if (!ric_project_bundle_encode(staging, capacity, state, &written) ||
        written != RIC_PROJECT_BUNDLE_SIZE)
        return 0;
    return write_slot(context, staging, written) == 0;
}
#endif
