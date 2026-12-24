#ifndef MARBLES_RINGS_RUNTIME_BINDINGS_H_
#define MARBLES_RINGS_RUNTIME_BINDINGS_H_

#include <stdint.h>
#include "marbles_runtime_outputs.h"
#include "marbles_routing.h"

#ifdef __cplusplus
extern "C" {
#endif
void marbles_rings_runtime_bindings_get(
    volatile marbles_runtime_event_queue_t **queue,
    const marbles_routing_t **routing,
    uint8_t *pitch_span);
#ifdef __cplusplus
}
#endif

#endif
