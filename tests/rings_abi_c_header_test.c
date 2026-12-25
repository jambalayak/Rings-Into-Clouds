/* C compilation check for the stable Rings part-level ABI. */
#include "rings_clouds_abi.h"

_Static_assert(RIC_RINGS_ABI_PITCH == 5u, "native PITCH encoding");
_Static_assert(sizeof(ric_rings_voice_command_t) == 16u, "owner command ABI layout");
#include "rings_event_transaction_storage.h"

int main(void)
{
    ric_rings_performance_t performance = {0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4};
    ric_rings_patch_t patch = {0.5f, 0.5f, 0.5f, 0.5f};
    ric_rings_strum_event_t event = {7u, 1u, 0u};
    return (int)(performance.chord + (int)patch.position) == 4 &&
           event.sample_offset == 7u && event.source_mask == 1u &&
           event.reserved == 0u &&
           sizeof(ric_rings_event_storage_t) >= sizeof(ric_rings_event_transaction_t) &&
           sizeof(ric_rings_event_workspace_t) <= sizeof(ric_rings_event_storage_t) ? 0 : 1;
}
