// SPDX-License-Identifier: GPL-3.0-only
// Compile-only target ABI probe. The exported symbol's ELF size equals
// sizeof(OwnerStream) under the actual PI32v2 ABI; this object is never linked
// into firmware and therefore does not consume target RAM or POOL.
#include "rings_owner_stream_bridge.h"
#include "rings_event_transaction.h"

extern "C" {
__attribute__((used))
extern const unsigned char ric_owner_stream_target_size_probe[
    sizeof(ric::rings_event::OwnerStream)] = {0u};
__attribute__((used))
extern const unsigned char ric_event_transaction_target_size_probe[
    sizeof(ric_rings_event_transaction_t)] = {0u};
}

extern "C" {
__attribute__((used))
extern const unsigned char ric_event_transaction_target_size_probe[
    sizeof(ric_rings_event_transaction_t)] = {0u};
}
