# Clouds interpolation endpoint safety probe

Date: 2026-11-29

## Scope

An isolated diagnostic experiment against the pinned Mutable Instruments Clouds
and stmlib revisions. The experiment changes only generated source overlays in
the CI workspace. It does not edit either third-party submodule, firmware DSP
source, audio routing, or protected branches.

Pinned revisions:

- eurorack: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- stmlib: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

## Finding and narrow guard

Pinned `stmlib::Interpolate(table, index, size)` multiplies the normalized
index by `size`, then reads both `table[index_integral]` and
`table[index_integral + 1]`. It does not clamp the index. At an exact
normalized input of 1.0, the second read is one element beyond a table declared
with `size + 1` entries.

The experiment guards three call sites only:

| Call site | Normalized input | Table scale | Guard |
|---|---|---:|---|
| Clouds dry/wet crossfade | interpolated `dry_wet` | 16 | values >= 1.0 become `0.99999994f` |
| Granular grain size | `parameters.size` | 256 | values >= 1.0 become `0.99999994f` |
| Grain window envelope | calculated `gain` | 4096 | values >= 1.0 become `0.99999994f` |

`0.99999994f` is the largest IEEE-754 float32 value below 1.0. Values below
the endpoint are unchanged. The generic stmlib interpolator and its other
callers are untouched.

## Host sanitizer and audio comparison

The host harness exercises the real pinned GranularProcessor path at exact
1.0 and immediately below 1.0. It fills and freezes the recording buffer,
triggers granular playback, selects the LUT grain envelope, and processes
through the crossfade path. A fixed stmlib random seed ensures identical
grain-pan sequences for the A/B comparison.

ASan/UBSan host job passed:

- Endpoint render peak: 17,523 for both renders.
- Maximum sample delta: 0 int16 counts.
- Mean absolute sample delta: 0.
- Recording, playback, Freeze, mode switching and all 16 mode/quality matrix
  cases also passed with the 40,944-byte recording-capacity profile.
- No sanitizer or buffer-guard errors were reported.

This demonstrates no measurable change in the tested endpoint audio. It is
not a complete subjective sound-equivalence test and is not a physical FM-1
test.

## FM-1 target compile-only check

The endpoint-guarded overlay compiled all 15 pinned Rings/Clouds/stmlib C++
translation units with the pi32v2 target compiler.

Target compile-only run:

- 15 translation units compiled.
- Five-model Rings Part size: 110,384 B.
- Clouds processor size: 8,688 B.
- No firmware link, installable image, `.bin`, or `.fwsc` package generated.
- No DSP object constructed or executed on target.

The endpoint guards are small call-site input checks; target object-size
measurement for the Clouds processor remained 8,688 B.

## Change boundary and next gate

The committed files are experiment scripts, test harness changes, a
compile-only workflow, and this documentation. The actual three DSP edits
exist only in generated CI source overlays.

Do not merge this branch or promote the guards to production without a separate
review/approval. Before promotion, review every other caller of
`stmlib::Interpolate` for independent endpoint assumptions and run the
firmware's broader audio regression suite. Physical FM-1 testing remains
required before any release.
