# Rings live audio integration gate

Status: design audit only. The pinned Rings DSP, C ABI, sample-rate bridge and
sample-positioned T1/T2 event path have host coverage, but none is connected to
the production FM-1 audio renderer yet. Do not expose engine ID 15 or claim
Harbour/hardware playback until the gates below are implemented and tested.

## Confirmed production seams

- `fx.c::mix_part()` obtains one mono part buffer, calls `track_render()`,
  then applies the ordinary mono insert/mute/level/pan path into stereo mix.
- `voice.c::track_render()` calls the engine's optional `post(t, out, n)`
  after its voices, including when no voice is active.
- The `engine_t::post` contract is mono: it receives one `int32_t *out`
  and returns 1 while its tail sounds. It cannot preserve Rings' independent
  OUT and AUX outputs.
- Rings' C ABI owns exactly one static `rings::Part` and one Strummer. This
  matches the product decision to ship one Rings instrument, not two.
- `rings_stream_bridge.h` already keeps independent OUT/AUX streams through
  the rate converter, but its result is not consumed by the production mixer.
- `fm1_main()` currently calls only `ric_dsp_link_anchor()` for link
  retention. DSP construction/initialisation is intentionally absent.
- `tools/build.py` adds the Rings/Clouds C++ objects only for
  `FELUCCA_RIC=1`, the diagnostic link switch. The ordinary runtime switch
  does not link those objects.

## Integration decisions

1. Keep engine ID 15 reserved and hidden until the production renderer,
   boot lifecycle, note handling, UI, project validation and target tests land
   together. Do not map it to ANALOG or another legacy engine.
2. Do not use `engine_t::post` as the final Rings renderer: its mono contract
   would collapse OUT/AUX. Add a Rings-specific stereo render seam in
   `mix_part()` (or a carefully designed stereo engine hook) so OUT and AUX
   reach the left/right mix independently before the common master path.
3. Keep one global Rings Part/Strummer, with one persistent stream bridge and
   one performance/patch state. Do not instantiate one per live part.
4. Construct and initialise DSP during boot, after RAM clearing and before
   audio/CPU2 starts. Never construct, initialise, allocate or change model
   from the audio interrupt. Define a separate production-link build switch;
   do not overload the diagnostic `FELUCCA_RIC` meaning.
5. The live Rings note path must translate note-on into Rings pitch plus a
   sample-positioned strum, and handle note-off/retrigger/tail semantics
   without depending on the legacy per-voice renderer to make the sound.
6. The bridge's OUT/AUX, event scheduler and DSP state must be safe under both
   one-core and CPU2 rendering. UI writes to model/patch/performance state need
   a coherent block-boundary handoff.
7. Keep Drums on legacy project Track 4 (project index 3) and Rings on legacy
   project Track 1 (project index 0). Preserve serialized four-track project
   layout; the two live slots are a runtime mapping only.

## Required verification before enabling ID 15

- Host test the stereo mix seam with independent OUT/AUX signals, mono effects
  policy, pan/level/mute, and the ordinary Drums path.
- Test note-on, note-off, retrigger, overlapping notes, all five Rings models,
  and natural resonator tail completion.
- Test one-core and CPU2 ownership/ordering; prove the Rings processor is
  never entered concurrently.
- Compile/link the actual production C++ objects under a distinct runtime
  build flag, then inspect target RAM/POOL and audio-cycle budgets.
- Run the existing host DSP/ABI/stream tests and project/engine regression
  tests; add all touched paths to the appropriate CI filters.
- Only after those checks: register the Rings descriptor, add ID 15 to
  `ENGINE_ORDER`, set the Rings default on the mapped project track, and
  permit ID 15 in project validation.

The existing diagnostic link map, host bridge tests and Harbour raw-tick
benchmarks are not proof of live FM-1 audio playback or target CPU performance.
