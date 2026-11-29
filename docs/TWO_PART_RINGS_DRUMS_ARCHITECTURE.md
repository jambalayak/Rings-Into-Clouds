# Two-part Rings + Drums architecture

## Product target

- Part 1 / Track 1: one authentic Mutable Instruments Rings instrument.
- Part 2 / Track 2: the dedicated eight-lane DRUM engine.
- Marbles remains a sequencer / modulation source for Rings; it is not an audio part.
- Clouds remains an optional, bypassable processor for Rings; it is not an audio part.
- No other melodic synth engines are selectable or built into the final instrument.

## Native project format — clean break

RINGS INTO CLOUDS does not need to open, import, migrate, or preserve existing SLOOP/Felucca FUN1..FUNA projects or saves. Do not retain the historical four-track project layouts, FM6 patch records, DIGITAL conversion, legacy engine IDs, or old-project migration code solely for compatibility.

Define a new versioned native project format for this instrument. Its schema must represent:
- the single Rings instrument and all five supported models;
- Marbles sequencing, randomisation, clock and modulation state;
- Clouds mode and complete processor parameters, including freeze/buffer-related state where safely serializable;
- the dedicated drum part's kit, lane levels and pattern data where part of the saved performance;
- shared tempo, transport, scale, sequencing, modulation assignments and project name.

The native format must have explicit magic, version, size and integrity validation. Unknown versions and malformed data must fail safely without partially applying state. Loading a project must reset omitted optional state to documented defaults. Saving and loading must round-trip every supported field. There is no legacy importer and no silent conversion from SLOOP projects.

Keep live performance architecture distinct from serialized data. Live audio parts remain Track 1 Rings and Track 2 Drums; Marbles and Clouds are modules associated with Rings, not extra audio tracks. Do not change audio DSP connections as part of this storage redesign.

## Memory and build strategy

- Reduce active audio-part count and per-part engine memory only after all live loops use the active-part count.
- Keep Rings DSP, all five Rings models, original decay and resonator quality intact.
- Keep the full drum engine.
- Remove every non-Rings melodic engine from the final target image, including its DSP, tables, factory presets, selection UI, editor protocol and storage support. Because this is a clean break, do not retain legacy project importers, preset converters, migration code or stable engine IDs solely for compatibility.
- Keep only the Rings and Drums live audio parts. Convert all runtime loops, arrays, MIDI routing, UI navigation, song lanes and editor protocol to the two-part model before changing the shared part-count constants.
- Marbles and Clouds allocations are handled independently; neither is removed to save track memory.
- Do not assume a bypassed Clouds processor releases its allocated buffers.

## Required validation

1. Native RINGS INTO CLOUDS project round-trip tests only; include Rings, Marbles, Clouds and dedicated Drums state. Reject FUN1..FUNA inputs safely.
2. Song-chain tests for all slot/silent-lane combinations and section transitions.
3. MIDI input/output routing tests, including old channel assignments and drum-grid input.
4. Sequencer, recording, probability, conditions, ratchets, nudges, automation and parameter-lock regression tests.
5. Rings model / audio regression tests and drum regression tests.
6. Target linker diagnostics for ordinary RAM, POOL and flash; compare against the current baseline.
7. Full CI on this isolated branch. No merge or promotion without explicit approval.

## Current status

This branch is an architecture checkpoint only. No runtime code or project format has been changed yet. The main risks are the shared four-track live/storage constant, the legacy FUN serialization coupling and ensuring the new two-part format preserves all Rings/Marbles/Clouds/Drums state.