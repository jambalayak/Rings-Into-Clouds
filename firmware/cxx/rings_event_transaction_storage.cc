/* SPDX-License-Identifier: GPL-3.0-only
 * Strict Rings-only producer transaction storage.
 *
 * Linked only by the strict Rings-only target diagnostic. This is bounded
 * zero-initialised producer state, not an audio route or DSP activation.
 */
#include "rings_event_transaction.h"

extern "C" {
__attribute__((used, aligned(4)))
ric_rings_event_transaction_t ric_rings_event_transaction_storage;
}
