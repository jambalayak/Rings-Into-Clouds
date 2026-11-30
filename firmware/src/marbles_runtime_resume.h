/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: resume a restored Marbles generator without restoring
 * transient transport or queued events. */
#ifndef RIC_MARBLES_RUNTIME_RESUME_H
#define RIC_MARBLES_RUNTIME_RESUME_H
#include <stdint.h>
#include "marbles_engine.h"
#include "marbles_transport.h"

static inline void marbles_runtime_resume_reset(
    marbles_transport_t *transport,
    marbles_event_queue_t *queue,
    marbles_event_t *pending,
    uint32_t *interval_samples,
    uint8_t *runtime_playing,
    volatile uint8_t *event_note,
    volatile uint8_t *event_gate,
    volatile uint8_t *event_pulse,
    volatile uint8_t *event_step)
{
    if (transport) marbles_transport_stop(transport);
    if (queue) marbles_event_queue_init(queue);
    if (pending) {
        pending->interval_samples = 0u;
        pending->note = 60u;
        pending->gate = 0u;
        pending->pulse = 0u;
        pending->step = 0u;
    }
    if (interval_samples) *interval_samples = 0u;
    if (runtime_playing) *runtime_playing = 0u;
    if (event_note) *event_note = 60u;
    if (event_gate) *event_gate = 0u;
    if (event_pulse) *event_pulse = 0u;
    if (event_step) *event_step = 0u;
}
#endif
