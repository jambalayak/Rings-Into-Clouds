# Rings 16-bit delay storage host experiment

Status: **experimental only; neither 16-bit format is approved for production**.

This experiment compares the pinned upstream float delay lines with two 16-bit storage formats while leaving the Rings DSP calculations, delay capacities, read/write ordering, interpolation and model code unchanged.

## Reproducibility

- Feature branch: `feature/marbles-complete-generator`
- Experiment commit: `66e5bc3ea75c20b6a7e5ebf6c238309ebbf8f274`
- Workflow run: [48514015655](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/48514015655)
- Pinned eurorack source: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- Pinned nested stmlib source: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`
- Host sample rate: 24 MHz / 544 = 44,117.647 Hz
- Matrix: 5 Rings models × polyphony 1/2/4 × MIDI notes 36/60/84 × 5 excitation/parameter profiles = 225 cases.

The test runs float and compact variants side by side in one process. Each corresponding block is rendered with the same input and reseeded random source. The comparison checks finite output, waveform SNR, RMS ratio/error, peak values and delay-storage saturation/overflow. Detailed per-case metrics are uploaded as the workflow artifact.

## Storage size

Host compiler `sizeof(rings::Part)`:

| Representation | Part size | Difference from float |
|---|---:|---:|
| Upstream float delay lines | 110,624 B | — |
| Signed 16-bit Q2.75 | 61,472 B | −49,152 B |
| IEEE binary16 | 61,472 B | −49,152 B |

The 49,152-byte reduction matches the halving of the eight main and eight stiffness delay arrays. These are host object sizes, not target linker measurements.

## Results

### Signed 16-bit Q2.75

- 1,718 delay-storage saturations across the matrix.
- Worst case: Quantized Sympathetic Strings, polyphony 4, MIDI 84, dark profile: **0.95 dB SNR**.
- Saturations concentrate in Sympathetic Strings and Quantized Sympathetic Strings; the Q2.75 range is insufficient for every tested resonant peak.
- This representation is rejected.

### IEEE binary16

- No binary16 overflow events across the matrix.
- It substantially improves the sympathetic-string results relative to fixed-scale Q2.75, but still has severe low-SNR cases.
- Worst case: Quantized Sympathetic Strings, polyphony 4, MIDI 84, dark profile: **21.28 dB SNR**.
- Sympathetic Strings, polyphony 1, MIDI 84, long-decay profile: **28.42 dB SNR**.

Mean / worst-case SNR by model and polyphony (15 cases per row):

| Model | Polyphony | Mean SNR | Worst SNR |
|---|---:|---:|---:|
| Modal | 1 | 323.0 dB | 311.0 dB |
| Modal | 2 | 322.6 dB | 311.0 dB |
| Modal | 4 | 322.5 dB | 311.0 dB |
| Sympathetic Strings | 1 | 57.6 dB | 28.4 dB |
| Sympathetic Strings | 2 | 54.9 dB | 34.9 dB |
| Sympathetic Strings | 4 | 55.2 dB | 32.9 dB |
| String | 1 | 66.1 dB | 51.4 dB |
| String | 2 | 62.0 dB | 47.6 dB |
| String | 4 | 61.9 dB | 45.1 dB |
| FM Voice | 1 | 335.3 dB | 325.5 dB |
| FM Voice | 2 | 333.9 dB | 323.7 dB |
| FM Voice | 4 | 333.6 dB | 323.7 dB |
| Quantized Sympathetic Strings | 1 | 63.5 dB | 39.5 dB |
| Quantized Sympathetic Strings | 2 | 60.4 dB | 45.0 dB |
| Quantized Sympathetic Strings | 4 | 58.3 dB | 21.3 dB |

Modal and FM Voice are effectively identical to float because these tested paths do not use the String delay arrays. Their very high SNR values are therefore not evidence of compact delay quality.

## Decision

**Do not replace the production float delay lines with either tested 16-bit format.**

Binary16 avoids overflow and saves 49,152 host bytes, but its worst sympathetic-string cases are not acceptable. The result is a memory/quality trade-off, not a transparent optimisation.

Keep the original float delay storage while investigating a higher-precision compact representation or a different memory architecture. A packed 24-bit representation is a separate candidate and must be tested against the same five-model/polyphony matrix before any decision.

## Scope and safety

- Test-only overlays live under `tools/rings_delay_test`.
- The pinned upstream submodule is not modified.
- No production firmware renderer, C ABI, memory placement or linker settings changed.
- No target firmware build, Harbor package, audio routing, merge or release was performed.
- No target CPU cost or physical FM-1 audio quality is established by this host experiment.
