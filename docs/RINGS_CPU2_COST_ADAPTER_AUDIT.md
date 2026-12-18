# Rings CPU2 Cost Adapter Audit

Branch: `feature/rings-audio-consumer`
Source revision inspected: `702652e97263dea03ebc3e6676fa70c9bbde3bd9`

## Findings

The existing cost estimator and split policy are in `firmware/src/fx.c`.

- `mix_part()` renders the track, then writes its cost to `part_cost[]`.
- In RIC runtime, the index is `project_live_part(project_track_index)`, not the project-track index.
- `mix_split()` sums every live-slot cost into `all`, then considers only masks accepted unchanged by `live_cpu2_part_mask()`.
- The CPU2 mask excludes Rings. Consequently Rings contributes to the CPU0 side of the estimated total workload but cannot be selected for CPU2.
- `mix_block()` calls `C1_SPLIT()` before rendering the current block. The split therefore uses the previous completed block's costs. The current block's render updates the estimates for the next block.
- If no part is handed to CPU2, all live parts render on CPU0. If a handed-off render fails, the mask is cleared and all parts render on CPU0.

## Dedicated Rings adapter requirements

A dedicated Rings branch must preserve the estimator's one-block-lag contract:

1. Write the Rings estimate for live slot `LIVE_PART_RINGS` (slot 0) after its render each block.
2. Write the estimate even when the Rings part has no incoming events or notes, because the selected policy is continuous rendering while the Rings route is enabled.
3. Include the full measured/estimated Rings workload: all active model DSP, configured polyphony, event processing, float-to-FM stereo conversion, output mix, and any always-run bookkeeping. Do not reuse `ENG_VCOST` as if Rings were a generic voice engine.
4. Keep Rings excluded from every CPU2 mask. The Rings cost remains in `all`, representing CPU0 work.
5. If the Rings route is disabled or replaced, explicitly define whether its DSP is drained, preserved, or reset. The cost entry must then reflect the actual work performed; do not leave a prior active cost behind.
6. Keep the Drums estimate indexed by `LIVE_PART_DRUMS` (slot 1) and retain the current generic estimate for it unless separately audited.

## Initialization and edge cases

- `part_cost[]` has static storage duration and begins zero-initialized. The first split therefore has no measured previous-block estimate and will not offload work based on an uninitialized value. After the first render, each live slot should have a valid estimate for the next split.
- The existing host-only `host_render_skip_part` diagnostic returns from `mix_part()` before writing `part_cost[]`. This deliberately skips part work for counterfactual rendering tests; it is not a production lifecycle pattern. A dedicated Rings route must not copy that early-return behavior unless the cost is intentionally set to zero and the diagnostic semantics require it.
- The generic estimator includes a 60-unit DIST/INSERT allowance while voices or a tail are active. That allowance is not a suitable substitute for continuous Rings DSP cost.
- Current split policy uses a fixed `C1_HAND=40` handoff penalty. The Rings estimate should be measured in compatible units before deciding whether this penalty or the split heuristic needs adjustment.

## Verification still required

- Measure the dedicated Rings route on target across all five models and 1/2/4 polyphony, with representative event densities.
- Confirm that the estimate is updated on every rendered block, including no-event/no-note blocks.
- Confirm route disable/replacement transitions cannot leave stale Rings cost.
- Validate CPU0/CPU2 split behavior with Rings permanently CPU0 and Drums as the only eligible CPU2 part.
- Do not claim balanced dual-core performance from Harbour emulator ticks or host estimates; use target measurements.

## Scope

This is a source audit only. It does not connect the production Rings renderer, change the split algorithm, change baselines, or authorize firmware installation/flashing.
