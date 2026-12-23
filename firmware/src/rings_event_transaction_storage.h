/* SPDX-License-Identifier: GPL-3.0-only
 * Shared C/C++ transaction backing with a post-consumption workspace view.
 *
 * Producers write only .transaction during events_block(). After the consumer
 * has completely expanded that transaction and retained all delayed commands,
 * the same storage may be reused through .workspace for transient audio
 * buffers. Never switch views while a transaction cursor/read is live.
 */
#ifndef RIC_RINGS_EVENT_TRANSACTION_STORAGE_H
#define RIC_RINGS_EVENT_TRANSACTION_STORAGE_H

#include <stdint.h>
#include "rings_event_transaction.h"

#define RIC_RINGS_EVENT_WORKSPACE_FRAMES 141u
#define RIC_RINGS_EVENT_WORKSPACE_COMMAND_BYTES 1024u

typedef struct {
    /* Reused first for compact pending records, then for public ABI commands. */
    uint32_t command_scratch_words[RIC_RINGS_EVENT_WORKSPACE_COMMAND_BYTES / sizeof(uint32_t)];
    float exciter[RIC_RINGS_EVENT_WORKSPACE_FRAMES];
    float rings_out[RIC_RINGS_EVENT_WORKSPACE_FRAMES];
    float rings_aux[RIC_RINGS_EVENT_WORKSPACE_FRAMES];
    /* Typed interleaved Q15 scratch for the 32-frame post-mix effect boundary.
     * This remains inside the transaction/workspace union and must only be
     * used after the producer transaction has been fully consumed. */
    int16_t effects_q15[2u * 32u];
} ric_rings_event_workspace_t;

typedef union {
    ric_rings_event_transaction_t transaction;
    ric_rings_event_workspace_t workspace;
} ric_rings_event_storage_t;

#ifdef __cplusplus
extern "C" {
#endif
extern ric_rings_event_storage_t ric_rings_event_storage;
#ifdef __cplusplus
}
#endif

static inline ric_rings_event_transaction_t *ric_rings_event_transaction_get(void)
{
    return &ric_rings_event_storage.transaction;
}

static inline ric_rings_event_workspace_t *ric_rings_event_workspace_get(void)
{
    return &ric_rings_event_storage.workspace;
}

/* Keep existing producer call sites source-compatible while replacing the
 * old standalone transaction object with the typed union's transaction view. */
#define ric_rings_event_transaction_storage (*ric_rings_event_transaction_get())

typedef char ric_rings_event_storage_size_check[
    sizeof(ric_rings_event_storage_t) >= sizeof(ric_rings_event_transaction_t) ? 1 : -1];
typedef char ric_rings_event_workspace_size_check[
    sizeof(ric_rings_event_workspace_t) <= sizeof(ric_rings_event_storage_t) ? 1 : -1];
typedef char ric_rings_event_workspace_fits_transaction_check[
    sizeof(ric_rings_event_workspace_t) <= sizeof(ric_rings_event_transaction_t) ? 1 : -1];

#endif
