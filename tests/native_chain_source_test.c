/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <string.h>
#include "../firmware/src/native_chain_source.h"

int main(void)
{
    ric_project_bundle_state_t bundle;
    ric_native_chain_source_t out, old;
    unsigned i;
    memset(&bundle, 0, sizeof bundle);
    bundle.sequence.rings = (ric_sequence_timing_t){16,2,12,64,1,0};
    bundle.sequence.drums = (ric_sequence_timing_t){32,3,25,96,0,0};
    bundle.drums.engine_params[0] = 7u; /* kit must not enter the playback cache */
    for (i = 0; i < 64u; ++i) {
        bundle.sequence.rings_step[i].note[0] = (uint8_t)(48u + i % 24u);
        bundle.sequence.rings_step[i].n = 1u;
        bundle.sequence.rings_step[i].velocity = 90u;
        bundle.drums.step[i].note[0] = (uint8_t)(36u + i % 8u);
        bundle.drums.step[i].n = 1u;
        bundle.drums.step[i].hit = (uint8_t)(1u << (i % 8u));
        bundle.drums.step[i].velocity = 100u;
    }
    bundle.motion.count = 2u;
    bundle.motion.on = 3u;
    bundle.motion.event[0] = (ric_motion_event_t){3u, 0x84u, -12};
    bundle.motion.event[1] = (ric_motion_event_t){69u, 0x05u, 42};
    assert(ric_native_chain_source_extract(&bundle, &out));
    assert(out.rings_step[63].note[0] == bundle.sequence.rings_step[63].note[0]);
    assert(out.drums_step[63].hit == bundle.drums.step[63].hit);
    assert(out.timing[0].length == 16 && out.timing[1].length == 32);
    assert(out.motion.count == 2u && out.motion.on == 3u);
    assert(out.motion.event[0].place == 3u);       /* Rings remains runtime track 0 */
    assert(out.motion.event[0].param == 0x84u && out.motion.event[0].value == -12);
    assert(out.motion.event[1].place == (uint8_t)(3u * 64u + 5u)); /* Drums -> runtime track 3 */
    assert(out.motion.event[1].param == 0x05u && out.motion.event[1].value == 42);

    old = out;
    bundle.motion.event[1].place = 128u; /* retired live-part value */
    assert(!ric_native_chain_source_extract(&bundle, &out));
    assert(!memcmp(&old, &out, sizeof out));
    return 0;
}
