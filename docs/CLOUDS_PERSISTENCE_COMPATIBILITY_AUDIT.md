# Clouds persistence compatibility audit

Date: 2026-11-29

Branch: `rings-clouds-recording-capacity-probe`

Status: read-only source audit. No DSP source, persistence code, firmware project format, allocation, or audio behaviour was changed by this audit.

## Finding

The new 40,944-byte recording allocation changes the size of the raw Clouds persistent buffer blocks. The pinned upstream Clouds loader checks every block's tag and exact byte size. A buffer saved with the previous compact allocation is therefore rejected by the current allocation profile; it is not automatically expanded or migrated.

However, **RINGS INTO CLOUDS does not currently save or load Clouds' native persistent recording blocks at all**. The firmware C ABI exposes construct, init, prepare, process and size-query functions, but no Clouds save/load entry points. The firmware project serializer stores sequencer/project state and does not call `GranularProcessor::GetPersistentData()` or `LoadPersistentData()`. The host validation harness also contains no persistent-data save/load tests.

Consequently, there are no Clouds recording files produced by this firmware branch that need migration today. The compatibility issue is a future integration requirement, not a blocker for this isolated memory experiment. It is separate from the firmware's sequencer project file format.

## Pinned upstream format

Audited source: `pichenettes/eurorack`, commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`, `clouds/dsp/granular_processor.cc` and `granular_processor.h`.

The native save format is a sequence of tagged blocks:

- `stat`: `PersistentState` containing the two write-head positions, quality and spectral-mode flag.
- One `buff` block per active channel, containing the channel's raw buffer bytes.

`GetPersistentData()` sets each buffer block's size to `buffer_size_[num_channels_ - 1]`. The compact-profile overlay corrects the mono non-Spectral case so it saves only the recording area rather than the adjacent FX workspace.

`LoadPersistentData()` compares each incoming block's tag and size for exact equality with the currently expected block. On any mismatch it returns false. It has no input-length argument and does not perform a size conversion. After loading the state block it may change playback mode and quality, calls `Prepare()`, and rebuilds the expected block list before reading the audio blocks.

## Block sizes by profile

| Configuration | Earlier compact profile | New capacity profile |
|---|---:|---:|
| Stereo, either non-Spectral or Spectral: each channel block | 32,768 B | 40,944 B |
| Mono non-Spectral recording block | 32,768 B | 40,944 B |
| Mono Spectral arena block | 86,144 B | 94,320 B |

Thus the strict native loader rejects the earlier compact-profile block sizes when presented to the new capacity profile. The previous stock FM1_Locus allocation had still different sizes (65,408 B per stereo channel and 118,784 B for the mono large arena); those are not the sizes used by this experiment.

## Safe future compatibility design

Do not weaken the native loader's exact-size checks or pass an unbounded pointer into it.

When Clouds persistence is actually integrated, add a firmware-owned, length-bounded, versioned container around the native state. Its reader should:

1. Validate a magic value, schema version, declared total length, block count, tags, and per-block lengths before copying anything.
2. Recognize only explicitly supported historical layouts (including the 32,768-byte compact recording blocks and the 86,144-byte mono Spectral arena if such data is ever supplied).
3. Copy the legacy recording bytes into the beginning of the larger current recording region and zero-fill the newly added tail. For mono non-Spectral, copy only the recording block, never the FX workspace.
4. Validate quality, channel count, mode, write-head ranges and buffer lengths before calling `Prepare()` or resynchronizing write heads.
5. Write only the current version after a successful load. Keep project/song files separate from recorded-audio snapshots.

This is a design recommendation only; no migration implementation is justified until a real save/load feature and a source of legacy Clouds snapshots exist.

## Decision

Keep the 40,944-byte-per-channel experiment as an isolated diagnostic candidate. Do not add compatibility code now. Before any product integration, first define whether Clouds recordings are meant to persist across power cycles at all; if yes, implement and test the bounded versioned container as a separate, explicitly reviewed feature.
