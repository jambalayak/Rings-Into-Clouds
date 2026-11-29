#include <assert.h>
#include "rings_clouds_abi.h"

int main(void)
{
    ric_clouds_options_t options = {RIC_CLOUDS_MODE_GRANULAR, 0u, 0u};
    assert(ric_clouds_options_valid(&options));
    options.mode = RIC_CLOUDS_MODE_STRETCH;
    assert(ric_clouds_options_valid(&options));
    options.mode = RIC_CLOUDS_MODE_LOOPING_DELAY;
    assert(ric_clouds_options_valid(&options));
    options.mode = RIC_CLOUDS_MODE_SPECTRAL;
    assert(ric_clouds_options_valid(&options));
    options.bypass = 1u;
    assert(ric_clouds_options_valid(&options));
    options.mode = RIC_CLOUDS_MODE_COUNT;
    assert(!ric_clouds_options_valid(&options));
    options.mode = RIC_CLOUDS_MODE_GRANULAR;
    options.bypass = 2u;
    assert(!ric_clouds_options_valid(&options));
    options.bypass = 0u;
    options.quality = 1u;
    assert(!ric_clouds_options_valid(&options));
    assert(!ric_clouds_options_valid(0));
    return 0;
}
