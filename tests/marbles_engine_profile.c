/* SPDX-License-Identifier: GPL-3.0-only
 * Isolated PI32v2 compiler probe for Marbles generator code generation.
 * This translation unit is compiled to assembly only; it is never linked.
 * Keep this probe independent of firmware startup and hardware headers. */
#include "../firmware/src/marbles_engine.h"

__attribute__((used, noinline))
marbles_event_t ric_profile_marbles_engine_next(
    marbles_engine_t *engine,
    const marbles_control_t *control,
    uint32_t base_samples)
{
    return marbles_engine_next(engine, control, base_samples);
}
