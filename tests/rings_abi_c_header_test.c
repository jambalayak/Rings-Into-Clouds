/* C compilation check for the stable Rings part-level ABI. */
#include "rings_clouds_abi.h"

_Static_assert(sizeof(ric_rings_voice_command_t) == 16u,
               "owner command ABI must remain exactly 16 bytes");

int main(void)
{
    ric_rings_performance_t performance = {0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4};
    ric_rings_patch_t patch = {0.5f, 0.5f, 0.5f, 0.5f};
    ric_rings_strum_event_t event = {7u, 1u, 0u};
    ric_rings_voice_command_t command = {7u, 9u, RIC_RINGS_ABI_NOTE_ON,
        RIC_RINGS_ABI_SOURCE_SEQUENCER, 2u, 60u, 100u, 0u, 0u, 1u,
        RIC_RINGS_ABI_BATCH_NOTE_GROUP, 0u, {0u, 0u}};
    return (int)(performance.chord + (int)patch.position) == 4 &&
           event.sample_offset == 7u && event.source_mask == 1u &&
           event.reserved == 0u && command.sample_offset == 7u &&
           command.owner_id == 9u && command.kind == RIC_RINGS_ABI_NOTE_ON ? 0 : 1;
}
