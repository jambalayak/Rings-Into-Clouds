# RESONANT SKY working foundation — 2026-12-26

Recovery is deliberately separate from the full integration firmware. The source baseline is
`8f841efeb2ed8dce53ebdd6ce4bba8ae2f2015a7`; the existing integration and approved product
work are not replaced. Both apps below use the *same* external fm1-base platform, not the
old custom TIMER4/TIMER5/ALNK0 polling, render-ahead, LCD or profiling implementation.
They are not product firmware and no package is built by this branch's host workflow.

## Reference source and findings

- User-supplied MODFM1.zip SHA-256 `d78adf7e7238af0715b4a710e44219c2bb340ae6446533454e2c5fd3fb819dfd`.
  All three supplied package bytes match MODFM1's own SHA256SUMS. fm1rack.fwsc:
  `f2be2a2c03c165c15506c8cba0288e75a9c39b4d2e22c57c67ef3daaeed78576`.
  These are author-provided reference binaries; Harbor operation is not verified.
- MODFM1 app.c uses fm1-base app_render in the audio interrupt, 256 frames at 44.1 kHz,
  platform inputs, platform LEDs and input_only between UI frames. Its physical benchmark
  reports exact single-precision FPU and audible/non-NaN cases. This evidence is the author's
  hardware report, not proof of emulator behavior. MODFM1's embedded Rings optimizations
  include 24 kHz rate, shortened storage precision and model substitutions. Do **not** adopt
  those as sound-preserving changes.
- Adopt fm1-base **2d8ed748cdade582c65d9fc8d8cf17da4ddadec8** (the reference's documented
  package build revision). It owns DMA, the ISR, FPU setup, panel and LCD scheduling.
  Its app contract is MPL-2.0. No MODFM1 app source, preset bank or UI is copied.
  The new app files implement the platform interface; source attribution is in both
  fm1.toml files. Original Rings and stmlib remain MIT-licensed upstream submodules.
- First comparison: single core, 256-frame half, 44.1 kHz device callback, no USB audio,
  Bluetooth, sequencer, Clouds, drums or production profiler. USB/TRS MIDI remains
  available through platform input; USB audio/testing remains deferred.
- The local host tests use exact upstream app-interface headers and original DSP files
  fetched from pinned revisions (not a full platform build). Target Jieli compilation,
  actual DMA publication, panel scan behavior, runtime timing and memory reserves are
  not established by the host harness.

## Stage 1 — platform foundation

`foundation/` has a deliberately plain original UI, clean bounded reference triangle on the
keybed, 440 Hz on held PLAY, master gain and octave, MIDI note-on/off with source matching,
knob movement and button count, one 40-row display band per frame, LED writes on state
changes only, and a panic mute. Audio ownership is exclusively the platform callback.
The platform tone is diagnostic only; not a new instrument engine.

## Stage 2 — original dry Rings

`rings/` uses the same app and callback with the original unmodified upstream Rings
`Part`, fixed true STRING model, one voice, native 48 kHz, internal exciter, separate native
OUT/AUX, and natural release. No synthetic input waveform is passed to Rings. It starts
processing only after the first excitation and retains tails thereafter. No sample truncation,
reduced modal count, model remapping or early tail cutoff. The 48-to-44.1 kHz stereo linear
converter is a temporary, explicitly non-bit-exact fidelity compromise compared with
the production FIR. PLAY temporarily selects the independent reference and pauses Rings
processing; not a production transport. The legacy reverb buffer is present because the
upstream Part requires it, but its reverb model is never selected. Only the direct
dry STRING path is exposed; other models remain in the preserved integration work.

The provisional diagnostic package IDs are distinct and are not registered release IDs.
No packages created in this stage.

## Validation

```sh
# checked-out repository, clean pinned submodules
git submodule update --init --recursive
# obtain pinned fm1-base separately in the same workspace (with submodules)
FM1_BASE=/path/to/fm1-base bash recovery/tests/run.sh
python3 /path/to/fm1-base/tools/build.py recovery/foundation --host
python3 /path/to/fm1-base/tools/build.py recovery/rings --host
```

The tests execute the actual two app variants with a mocked platform and check startup
silence, key/PLAY, note release or audible retained tail, source-matched MIDI releases and
bounded MIDI work, octave, knob counter, no redundant LED writes, a single screen band
per frame, gain/mute and panic. A second test compares 44,100 stereo output samples against
an independent seeded upstream Part at 48 kHz and its specified linear interpolation,
including finite, audible and distinct stereo output and remaining tail. This proves the
host implementation, **not** the DAC, target performance or original FIR equivalence.
CI also builds both apps against the real pinned fm1-base host simulator; no target
package or release is produced.

## Progression gates

1. Load the existing, checksum-verified MODFM1 reference in Harbor (not physical flash);
   choose an actual Rings STRING preset and record clean sound and controls. If it too
   fails, compare desktop and Harbor before assuming a platform problem is solved.
2. After real host build passes, target-compile/link and check >=4 KiB RAM and >=8 KiB
   POOL reserves. Only package with explicit user approval. First listen to platform
   reference: ten minutes idle and repeated real note/PLAY, controls and LED check,
   no resets or additional late/missed/dropped frames in stable foreground.
3. Test true mono Rings on the identical platform/clock, sustain and natural tails,
   first single notes then repeated notes. Keep this checkpoint working before adding
   anything. Capture firmware and emulator counters separately; target 25% real-time
   margin and zero underruns during sustained play. If STRING fails, stop and measure
   actual callback times in the simpler path, not the old full integration.
4. Restore production stereo FIR, then original remaining models (separate model
   budgets), then 2/4 voice event semantics. Optimize only against PCM comparison and
   measured target timing. A cheaper model or lower-rate mode, if required, must be
   exposed as a separate mode, never silently substituted as original.
5. Reintroduce Orbiter/standard sequencing, drums, Sky, master reverb and approved
   original UI one component at a time. Preserve exactly two product tracks and all
   existing workstreams. No merge, release, installation or physical flash without
   approval. Stop asking the user to trial new packages until automated gates pass.
