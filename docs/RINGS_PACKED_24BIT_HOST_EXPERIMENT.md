# Rings packed 24-bit delay storage host experiment

Status: **promising host-side candidate; not approved for production firmware**.

This experiment compares the pinned upstream float delay lines with a packed 24-bit float-like representation. The packed format stores the upper 24 bits of IEEE-754 binary32 after round-to-nearest, ties-to-even: one sign bit, eight exponent bits and fifteen fraction bits. It therefore retains the binary32 exponent range while reducing each delay sample from four bytes to three.

All delay-line arithmetic, interpolation, delay capacity, read/write ordering and Rings model code remain unchanged. Only the persistent delay-memory representation is replaced in the isolated host overlay.

## Reproducibility

- Feature branch: `feature/marbles-complete-generator`
- Implementation commit: `b7944533e44bec33bc2632f2e7de62bf8313fd2f`
- Formatting-fix commit: `183e272fe5aa57d56cbae716d131cf61967bf113`
- Workflow run: [48515253076](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/48515253076)
- Pinned eurorack source: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- Pinned nested stmlib source: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`
- Host sample rate: 24 MHz / 544 = 44,117.647 Hz
- Matrix: 5 Rings models × polyphony 1/2/4 × MIDI notes 36/60/84 × 5 excitation/parameter profiles = 225 cases.

Each case renders float, Q2.75, binary16 and packed-24 variants with matching inputs and per-block random seeds. Both output channels are compared. Metrics include waveform SNR, RMS ratio/error, peak values and non-finite storage events.

## Storage size

Host compiler `sizeof(rings::Part)`:

| Representation | Part size | Savings vs float |
|---|---:|---:|
| Upstream float delay lines | 110,624 B | — |
| Signed-16 Q2.75 | 61,472 B | 49,152 B |
| IEEE binary16 | 61,472 B | 49,152 B |
| Packed float-like 24-bit | 86,048 B | 24,576 B |

Packed-24 reduces the delay sample arrays by 25% and the complete host `Part` object by approximately 22.2%. These are host object sizes, not target linker or POOL measurements.

## Results

- All 225 cases completed.
- Packed-24 non-finite delay-storage events: **0**.
- Across the 135 cases that exercise the String delay lines (Sympathetic Strings, String and Quantized Sympathetic Strings), mean SNR was **91.99 dB**.
- Worst packed-24 case: Sympathetic Strings, polyphony 4, MIDI 84, long-decay profile: **74.5 dB SNR**.
- Worst String case: **76.1 dB SNR**.
- Worst Quantized Sympathetic Strings case: **74.8 dB SNR**.
- Modal and FM Voice do not use these delay arrays in the tested paths; their very high SNR values are not evidence of packed delay quality.

For comparison, the earlier binary16 worst case was 21.28 dB, and the signed-16 Q2.75 worst case was 0.95 dB. Packed-24 materially improves the tested sympathetic-string cases.

## Decision

Packed-24 is the strongest compact-storage candidate tested so far. Its 74.5 dB worst-case SNR and zero non-finite events are encouraging, but this host-only comparison does not establish that the quantisation is inaudible or that the packed accesses are efficient on the FM-1 target.

**Keep the production float delay lines unchanged for now.** Before considering integration, measure target CPU cost for packed reads/writes and verify target RAM/POOL placement and object size. Then perform a listening comparison on hardware if the target resource budget permits.

## Scope and safety

- Experimental overlays and runners are host-only under `tools/rings_delay_test` and `tools/rings_delay_packed24_host_test.py`.
- The pinned upstream submodule is not modified.
- No production firmware renderer, C ABI, memory placement or linker settings changed.
- No target firmware build, Harbor package, live audio route, merge or release was performed.
