# Stage 10M — SLOOP sequencing integration (phase 1)

Baseline: Stage 10L commit 44a645733ad73bf25bb0cb241a3930fb5eac5530.
Donor: SLOOP GPL-3.0, isod89/sloop-fm1 at bac9c05ea7627449405aa10e48da21d75b6c8c56, especially firmware/src/ui_layers.c and seq.c. Preserve upstream notices; this step editor adapts step activation/release and hold-edit semantics. The visual style and integration are RESONANT SKY.

## Phase 1
- SEQ cycles Orbiter, Melody, Drum Seq, as before.
- Melody piano roll and simultaneous eight-lane drum grid with selected lane and playhead.
- White keys set empty steps immediately; active steps clear on release unless the held step was edited.
- K1 note / drum lane, K2 BPM, K3 swing, K4 length. Hold a step and K1 changes pitch / moves its hit; PRESET selects the existing pattern; OCT selects the 16-step page.
- Melody black keys 1–2 select the page; keys 9–10 retain the accent/grain edits. Drum black keys 1–8 select the sound.
- ALGO remains available to adjust melody transposition while on that page. Existing EDIT + note step entry retained.
- Same Stage 10L transport, eight patterns, 32 steps, one note/step, eight drum lanes, existing three drum kits. No DSP, project format or Orbiter changes; unchanged tile redraws skipped.

## Phase 2+ — transport and storage
SLOOP uses ten-byte synth and drum steps, up to four notes, and 16 drum lanes. Do not copy its four-track synth architecture. Adapt to two tracks and eight approved drum lanes. Existing standard step is two bytes and drum step one byte; expanding eight patterns from 32 to 64 therefore costs 768 bytes per in-memory pattern set before new fields. The active pattern set plus the two-project bank would increase by at least 2304 bytes. Current pool margin above the 8192-byte project floor is only 472 bytes. The flash project record maximum is 3840 bytes; blindly doubling structures also risks breaking legacy project storage. Build a compact/versioned representation and migration, and verify the reserve floor and four preset slots before enabling 64 steps. Do not drop patterns or project slots without a deliberate decision.

The current lseq_tick emits one pitch/strum and one eight-lane mask per tick. Polyphonic chords, note durations, velocity, independent divisions/lengths, ratchets, nudges and parameter locks require a bounded event adapter and owner-safe scheduling. Keep independently selected Orbiter pitch/strum/drum source semantics and existing natural Resonator tails. Test routing, timing, recording, persistence, and active-clock switching before replacing the standard transport. No other SLOOP audio engines or drum kits are imported.
