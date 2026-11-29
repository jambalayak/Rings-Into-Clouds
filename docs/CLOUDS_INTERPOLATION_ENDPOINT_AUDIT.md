# Clouds interpolation endpoint audit

Date: 2026-11-29

Scope: read-only audit of the pinned Mutable Instruments Clouds DSP and its
pinned stmlib dependency. No DSP source, audio behavior, routing, or firmware
allocation was changed.

Pinned revisions:

- eurorack: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- stmlib submodule: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

## Root cause

The pinned `stmlib::Interpolate(table, index, size)` computes
`index *= size`, reads `table[index_integral]`, and unconditionally reads
`table[index_integral + 1]`. It does not clamp `index` or validate table
length. Consequently, an exact normalized endpoint of 1.0 reads one float
past a table whose declared length is `size + 1`.

## Confirmed endpoint hazards

| Call site | Table | Declared length | Scale | Exact endpoint |
|---|---|---:|---:|---|
| Clouds output crossfade | `lut_xfade_in`, `lut_xfade_out` | 17 | 16 | `dry_wet == 1.0f` reads element 17 |
| Grain envelope | `lut_window` | 4097 | 4096 | envelope gain 1.0 reads element 4097 |

Both are one-element-past-end reads under AddressSanitizer when the endpoint
is reached. The first was reproduced by the lifecycle harness using
`dry_wet = 1.0f`. The second was reproduced with the stock grain-window
interpolation when the grain envelope reaches its exact peak. The successful
lifecycle harness deliberately uses `dry_wet = 0.99f` and a triangular grain
envelope that does not call the window LUT; this avoids the hazardous paths
without changing DSP source.

## Additional statically identified candidate

`GranularSamplePlayer::ScheduleGrain()` also calls
`Interpolate(lut_grain_size, parameters.size, 256.0f)`. The resource header
declares `LUT_GRAIN_SIZE_SIZE == 257`, so `parameters.size == 1.0f` has the
same index-256 plus index-257 boundary problem. This is a direct consequence
of the generic interpolation implementation and table dimensions. It has not
yet been separately reproduced under ASan in a dedicated minimal test, so it
is recorded as a high-confidence static hazard rather than a third confirmed
runtime finding.

## Safe remediation choices for a future approved DSP change

1. Clamp normalized lookup inputs to the largest representable value below
   1.0 before calling `Interpolate`, at the parameter/call-site boundary; or
2. Add a valid guard element to each affected table and ensure its generated
   storage really includes that extra element.

The call-site clamp is likely the narrower change, but must be checked against
the intended end-point sound and parameter response. Do not change the generic
interpolator globally without auditing all its callers. A fix must add
boundary-focused ASan tests for crossfade, grain window, and grain size, plus
audio regression comparisons at values immediately below and exactly at 1.0.

## Recording/playback test correction

The previous lifecycle test processed 750 blocks of 32 input frames. That is
0.75 seconds of input, not three seconds. Low-fidelity processing downsamples
each block by two, so its 40,936-sample stereo recording ring needs about
2.559 seconds to fill. The earlier playback position could therefore point
into an unwritten region, causing a false silent-playback result.

The harness now processes 2,600 blocks (2.6 seconds), fills and wraps the
recording ring in all four quality settings, freezes it, and requires
non-silent playback. The updated ASan/UBSan host job passed:

- Stereo full fidelity: peak 15,062
- Mono full fidelity: peak 9,531
- Stereo low fidelity: peak 19,440
- Mono low fidelity: peak 15,026

This validates the host test stimulus and pinned DSP path; it is not a physical
FM-1 test.

## Change boundary

This audit is documentation only. No interpolation fix, DSP algorithm change,
audio routing change, installable firmware, or `.fwsc` package was produced.
