# Stage 12 dual Resonator plan

Bounded feasibility baseline: verified Stage 11I 5bfdec612a6a965f294414942e1a5d0842743300, app SHA a1fbafd473a3da456b94df57dbc14970d8dbeb5dfa9eabcdad36089f3511642d.

- Resonator 1: existing five physical modelling models, natural decay and MIDI / ENV behaviour unchanged.
- Resonator 2: separate, licensed upstream Rings string-machine Easter egg DSP (Disastrous Peace); own root, structure/chord, brightness/registration, damping/attack/decay, position/FX, effect selector, polyphony and volume. Both independently playable. No replacing the existing Drums, Sky or audio engines. Both share the existing Resonator track with separate sends and mixing.
- R1 / R2 precede destination abbreviations on Orbiter, standard sequencer and LFO routing. Distinguish trigger R1 STR from CV R1 STR by menu domain. S and D retained.
- HOME: Resonator 1 first, Resonator 2 second. Preserve access to all existing Resonator 1 banks; decide navigation during UI integration.
- SEQ cycles Orbiter generator page → Orbiter route page → standard melody → drums. Preserve EDIT routing access, transport and preset workflows.
- Orbiter output columns T1 T2 T3 Y X1 X2 X3; four independent destination rows, 28 slots. SELECT switches rows/banks (T and CV controls), physical 4-encoder mapping. Preserve saved destination IDs and existing two assignments; migrate new rows to OFF. Design storage migration and explicit R1/R2 routing without automatic destinations. No increase of project ABI until measured and versioned.
- Stage 12A: native size measurements, original full-FX host tests, isolated formant-only zero-delay candidate, memory feasibility. No package or working-firmware changes.
- Stage 12B: separately verified audio transport/mixer integration, performance measurement and memory engineering; decisions on FX/poly only following evidence.
- Stage 12C: second HOME page; Stage 12D: four-destination routing and source integration. No merges or packaging without authorization.

Fixed hard floors: 4096 B RAM, 8192 B DSP POOL. Stage 11I actual 4108/8652 B free; aim to retain these reserves. No degradation to existing voice counts, Sky, Drums, saves or sound to force fit. Host benchmark is directional only; actual hardware/Harbor timing remains required.
