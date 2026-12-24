#include <assert.h>
#include <math.h>
#include <stdint.h>
#include "rings_parameter_adapter.h"

static int near(float a, float b) { return fabsf(a - b) < 0.00001f; }

int main(void)
{
    ric_rings_performance_t performance = {};
    ric_rings_patch_t patch = {};
    ric_rings_parameter_defaults(&performance, &patch);
    assert(performance.strum == 0u);
    assert(performance.internal_exciter == 1u);
    assert(performance.internal_strum == 0u);
    assert(performance.internal_note == 0u);
    assert(near(performance.tonic, 0.0f));
    assert(near(performance.note, 0.0f));
    assert(near(performance.fm, 0.0f));
    assert(performance.chord == 0);
    assert(near(patch.structure, 0.5f));
    assert(near(patch.brightness, 0.5f));
    assert(near(patch.damping, 0.5f));
    assert(near(patch.position, 0.5f));

    assert(ric_rings_parameter_patch_from_slots(&patch, 0u, 127u, 64u, 0u));
    assert(near(patch.structure, 0.0f));
    assert(near(patch.brightness, 1.0f));
    assert(near(patch.damping, 64.0f / 127.0f));
    assert(near(patch.position, 0.0f));

    uint32_t model = 0u;
    assert(ric_rings_parameter_model_from_slot(4u, &model));
    assert(model == 4u);
    assert(!ric_rings_parameter_model_from_slot(5u, &model));
    assert(ric_rings_parameter_performance_from_slots(&performance, -12, 1u, 127u));
    assert(near(performance.tonic, -12.0f));
    assert(performance.internal_strum == 1u);
    assert(near(performance.fm, 1.0f));
    const ric_rings_performance_t performance_before = performance;
    assert(!ric_rings_parameter_performance_from_slots(&performance, -25, 0u, 0u));
    assert(!ric_rings_parameter_performance_from_slots(&performance, 25, 0u, 0u));
    assert(!ric_rings_parameter_performance_from_slots(&performance, 0, 2u, 0u));
    assert(!ric_rings_parameter_performance_from_slots(&performance, 0, 0u, 128u));
    assert(near(performance.tonic, performance_before.tonic));
    assert(performance.internal_strum == performance_before.internal_strum);
    assert(near(performance.fm, performance_before.fm));

    const ric_rings_patch_t before = patch;
    assert(!ric_rings_parameter_patch_from_slots(&patch, 128u, 0u, 0u, 0u));
    assert(!ric_rings_parameter_patch_from_slots(&patch, 0u, 128u, 0u, 0u));
    assert(!ric_rings_parameter_patch_from_slots(&patch, 0u, 0u, 128u, 0u));
    assert(!ric_rings_parameter_patch_from_slots(&patch, 0u, 0u, 0u, 128u));
    assert(near(patch.structure, before.structure));
    assert(near(patch.brightness, before.brightness));
    assert(near(patch.damping, before.damping));
    assert(near(patch.position, before.position));

    ric_rings_parameter_defaults(0, 0);
    assert(!ric_rings_parameter_patch_from_slots(0, 0u, 0u, 0u, 0u));
    return 0;
}
