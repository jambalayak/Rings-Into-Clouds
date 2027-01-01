# Stage 13O — Sky routing integration contract

Baseline: Stage 13N, commit 330c97cf05e976fb37b6077b1d0d329bc53e8c97.
Native verified general RAM reserve 6004 bytes; DSP pool reserve 10612 bytes.
Preserve the baseline package for Harbor A/B testing.

## Control and persistence

FX cycle: existing two Sky banks → Sky Routing → existing Master FX banks.
K1 Resonator 1, K2 Resonator 2, K3 Drums; each independently BYPASS/SKY.
K4 unassigned. Preserve Sky global enable and freeze behavior; bypass affects
only the source's new input to the shared Sky processor, not its dry path or
existing effect tail. Master reverb and chorus/overdrive remain independent.

Use the 3-bit mask in stage13o_preset_routing.py. Default 3 is the exact
Stage 13N route (R1+R2 into Sky, drums bypass). Preserve factory audio of 50
unselected presets, including both drones. The existing global Sky bypass
may still make some otherwise-routed sources dry. Do not turn it on for
unselected records.

Reserve the top bit of each of the 3 persisted master FX bytes for the
deviation from default. Decode the route bits independently, mask these
bits out before master FX parameter restore, and update capture. No bank
size or user slot count change. Old saves with zero high bits migrate to
the legacy route; new saves are not promised to load correctly in older FW.

## Audio worker boundary and memory

The first worker mixes R2 into R1 before sending a completed batch to the
Sky/mix worker. The drum renderer currently runs downstream of Sky. The
new route must preserve the existing combined dry bus and capture an
independently selected floating-point source bus before the R2 addition.

A straight pair of new stereo float buffers for two six-tick, 48-frame
batches would require 4608 bytes, leaving only 6004 bytes in DSP pool
if entirely allocated there. This violates the previously used 8192-byte
pool reserve threshold; do not simply allocate it.

Investigate reusing dead per-tick Rings/R2 parameter snapshots after the
first worker has copied them locally, then keeping the remaining two-batch
selected L/R streams split across RAM and DSP pool. At 12 ticks, one entire
float channel is 2304 bytes. The other channel's suffix could occupy RAM,
with its prefix residing in the retired snapshot union. Determine the
actual sizeof/alignment from the native link; this is a candidate, not a
validated layout. Keep the previous minimum general RAM 4096 and DSP pool
8192; target higher reserves where possible. Keep the full floating point
sample resolution and existing USB routing. Do not change audio block size,
polyphony, effect quality, or move the entire R2 engine to the other worker
as a shortcut.

When both resonators are selected and drums are bypassed, preserve the
original downsample input expression and original dry/master path bit for
bit. When splitting resonators, retain both dry signals and send only the
selected contributions. For drum send, generate the existing drum block
before Sky input mixing, using the existing per-tick event snapshot and
level smoothing (no second synthesis call); preserve the legacy downstream
dry/send path, and add a bounded Sky input contribution only when selected.
Keep route smoothing worker-owned; snapshots must not be read half-updated.
Do not reset/clear Sky tails on route changes. Protect high feedback and
simultaneous three-source loading, including transient headroom.

## Required gates before packaging

- All 8 masks: isolated R1, R2 and Drums injection, no bleed to Sky from
  bypassed sources; dry path and stereo preserved; transitions during PLAY.
- Exact PCM for all 50 unselected factory presets against Stage 13N.
- Each of the 14 selected presets: actual Sky routing verified, sustained
  stereo playback, zero clipped samples, no runaway feedback.
- Save/recall all 8 user masks; old Stage 13N user records decode as 3;
  16 slots preserved, master FX parameters and storage ABI unchanged.
- Retain stop-on-recall and same-frame recall precedence; test all 64
  presets and repeated routing changes, including high feedback.
- Native linked general RAM, DSP pool, stack/call footprint and performance
  measured; confirm one Sky processor, no additional effect instance.
- Only then package the new standalone Stage 13O and verify SHA-256.
