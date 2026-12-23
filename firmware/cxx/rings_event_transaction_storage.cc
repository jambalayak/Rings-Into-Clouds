/* SPDX-License-Identifier: GPL-3.0-only
 * Typed shared transaction/workspace backing for the Rings audio consumer.
 */
#include "rings_event_transaction_storage.h"

extern "C" {
__attribute__((used, aligned(4)))
ric_rings_event_storage_t ric_rings_event_storage;
}
