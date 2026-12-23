/* SPDX-License-Identifier: GPL-3.0-only
 * Shared C/C++ transaction backing with a post-consumption workspace view.
 *
 * Producers write only .transaction during events_block(). After the consumer
 * has completely expanded that transaction and retained all delayed commands,
 * the same storage may be reused through .workspace_words for transient audio
 * buffers. Never switch views while a transaction cursor/read is live.
 */
#ifndef RIC_RINGS_EVENT_TRANSACTION_STORAGE_H
#define RIC_RINGS_EVENT_TRANSACTION_STORAGE_H

#include <stdint.h>
#include "rings_event_transaction.h"

#define RIC_RINGS_EVENT_STORAGE_WORDS \
    ((sizeof(ric_rings_event_transaction_t) + sizeof(uint32_t) - 1u) / sizeof(uint32_t))

typedef union {
    ric_rings_event_transaction_t transaction;
    uint32_t workspace_words[RIC_RINGS_EVENT_STORAGE_WORDS];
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

static inline uint32_t *ric_rings_event_workspace_words_get(void)
{
    return ric_rings_event_storage.workspace_words;
}

/* Keep existing producer call sites source-compatible while replacing the
 * old standalone transaction object with the typed union's transaction view. */
#define ric_rings_event_transaction_storage (*ric_rings_event_transaction_get())

#if defined(__cplusplus)
static_assert(sizeof(ric_rings_event_storage_t) >= sizeof(ric_rings_event_transaction_t),
              "shared transaction storage must fit the transaction");
static_assert(alignof(ric_rings_event_storage_t) >= alignof(uint32_t),
              "shared workspace must be word aligned");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(ric_rings_event_storage_t) >= sizeof(ric_rings_event_transaction_t),
               "shared transaction storage must fit the transaction");
#endif

#endif
