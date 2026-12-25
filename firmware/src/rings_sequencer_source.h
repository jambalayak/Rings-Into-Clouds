/* SPDX-License-Identifier: GPL-3.0-only
 * Rings Into Clouds: mutually exclusive Rings sequencer-source selector. */
#ifndef RIC_RINGS_SEQUENCER_SOURCE_H
#define RIC_RINGS_SEQUENCER_SOURCE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum {
    RIC_RINGS_SEQUENCER_STANDARD = 0,
    RIC_RINGS_SEQUENCER_MARBLES = 1
};

uint8_t ric_rings_sequencer_source_get(void);
int ric_rings_sequencer_source_set(uint8_t source);

#ifdef __cplusplus
}
#endif
#endif
