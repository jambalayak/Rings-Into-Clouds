/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include "../firmware/src/rings_sequencer_source.h"

int main(void)
{
    const uint8_t destinations[] = {
        RIC_ROUTING_PITCH, RIC_ROUTING_STRUM, RIC_ROUTING_DRUMS
    };
    for (unsigned r = 0; r < 256; ++r) {
        assert(!!ric_routing_valid((uint8_t)r) == (r < 8));
        for (unsigned d = 0; d < 3; ++d) {
            uint8_t bit = destinations[d];
            for (unsigned s = 0; s < 2; ++s) {
                uint8_t next = ric_routing_with_source((uint8_t)r, bit, s);
                if (r >= 8) {
                    assert(next == r);
                    continue;
                }
                assert(ric_routing_valid(next));
                assert(ric_routing_source(next, bit) == s);
                assert((next & ~bit) == (r & ~bit));
            }
            assert(ric_routing_with_source(r, bit, 2) == r);
        }
        assert(ric_routing_with_source(r, 0, 1) == r);
        assert(ric_routing_with_source(r, 3, 1) == r);
        assert(ric_routing_with_source(r, 8, 1) == r);
    }
    return 0;
}
