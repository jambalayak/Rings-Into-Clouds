// SPDX-License-Identifier: GPL-3.0-only
// Compile-only target ABI probe. The exported symbol's ELF size equals
// sizeof(OwnerStream) under the actual PI32v2 ABI; this object is never linked
// into firmware and therefore does not consume target RAM or POOL.
#include "rings_owner_stream_bridge.h"
#include "rings_event_transaction_storage.h"

extern "C" {
__attribute__((used))
extern const unsigned char ric_owner_stream_target_size_probe[
    sizeof(ric::rings_event::OwnerStream)] = {0u};
__attribute__((used))
extern const unsigned char ric_event_transaction_target_size_probe[
    sizeof(ric_rings_event_transaction_t)] = {0u};
__attribute__((used))
extern const unsigned char ric_event_storage_target_size_probe[
    sizeof(ric_rings_event_storage_t)] = {0u};
__attribute__((used))
extern const unsigned char ric_event_workspace_target_size_probe[
    sizeof(ric_rings_event_workspace_t)] = {0u};
#define RIC_OWNER_FIELD_SIZE_PROBE(name, field) \
  __attribute__((used)) extern const unsigned char \
      ric_owner_stream_##name##_size_probe[ \
          sizeof(((ric::rings_event::OwnerStream*)0)->field)] = {0u}
RIC_OWNER_FIELD_SIZE_PROBE(to_rings, to_rings);
RIC_OWNER_FIELD_SIZE_PROBE(to_fm, to_fm);
RIC_OWNER_FIELD_SIZE_PROBE(allocator, allocator);
RIC_OWNER_FIELD_SIZE_PROBE(pending, pending);
RIC_OWNER_FIELD_SIZE_PROBE(rings_out, rings_out);
RIC_OWNER_FIELD_SIZE_PROBE(rings_aux, rings_aux);
RIC_OWNER_FIELD_SIZE_PROBE(abi_scratch, abi_scratch);
RIC_OWNER_FIELD_SIZE_PROBE(exciter, exciter);
#undef RIC_OWNER_FIELD_SIZE_PROBE
#define RIC_TX_FIELD_SIZE_PROBE(name, field) \
  __attribute__((used)) extern const unsigned char \
      ric_event_tx_##name##_size_probe[ \
          sizeof(((ric_rings_event_transaction_t*)0)->field)] = {0u}
RIC_TX_FIELD_SIZE_PROBE(midi, midi);
RIC_TX_FIELD_SIZE_PROBE(midi_bulk, midi_bulk);
RIC_TX_FIELD_SIZE_PROBE(midi_group_order, midi_group_order);
RIC_TX_FIELD_SIZE_PROBE(midi_bulk_order, midi_bulk_order);
RIC_TX_FIELD_SIZE_PROBE(keyboard, keyboard);
RIC_TX_FIELD_SIZE_PROBE(sequencer, sequencer);
RIC_TX_FIELD_SIZE_PROBE(arp, arp);
RIC_TX_FIELD_SIZE_PROBE(strum, strum);
RIC_TX_FIELD_SIZE_PROBE(release_all_events, release_all_events);
#undef RIC_TX_FIELD_SIZE_PROBE
}

