# Packed-24 Rings PI32v2 target compile and code-generation audit

Status: **target compilation and size comparison passed; CPU suitability remains unproven**.

This is an isolated compile-only diagnostic using the FM-1's JieLi PI32v2 compiler. It does not link firmware, construct DSP objects, execute audio processing, alter the live mixer, or generate a Harbor package.

## Reproducibility

- Branch: `feature/marbles-complete-generator`
- Final audit commit: `c519a7e95a85414d3ea0c8c5b5ef1f3c0096f270`
- Successful workflow: [48520867328](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/48520867328)
- Artifact: [PI32v2 packed-24 and float assembly plus object files](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/48520867328/artifacts/16390704816)
- Pinned eurorack: `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
- Pinned nested stmlib: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`
- Compiler: JieLi PI32v2, `-target pi32v2 -mcpu=r3 -mfprev1 -Os`, C++11.
- Eight pinned Rings/stmlib translation units compiled successfully for the packed-24 overlay.
- The float and packed variants use the same five-model Part overlay and target flags.

## Target object sizes

| Object | Upstream float | Packed-24 | Saving |
|---|---:|---:|---:|
| `rings::Part` | 110,384 B | 85,808 B | 24,576 B |
| `rings::String` | 12,428 B | 9,356 B | 3,072 B |
| `rings::Strummer` | 524 B | 524 B | 0 B |

The packed-24 `Part` is 22.26% smaller than the target float `Part`. These are compiler-measured target object extents from compile-only size probes, not a final firmware memory map.

## PI32v2 code-generation comparison

Isolated wrappers call the same delay-line operations for both storage types. Instruction counts include each wrapper's compiler-generated prologue/epilogue and address handling. They are not cycle counts.

| Operation | Float instructions | Packed-24 instructions | Increase |
|---|---:|---:|---:|
| Write | 10 | 19 | +90% |
| Hermite read | 36 | 63 | +75% |
| Allpass read/write | 17 | 34 | +100% |

Packed-24's generated code contains native byte accesses and bit assembly:
- Hermite interpolation reads four stored samples: 12 byte loads.
- Allpass reads one stored sample and writes one: 3 byte loads and 3 byte stores.
- Write stores one sample: 3 byte stores.
- The packed wrapper assembly contains 11 shift operations and 10 insert operations across the three tested operations.
- No external arithmetic helper calls (`__aeabi_*`, `__divdi3`, `__udivdi3`, or `__muldi3`) were found.

The float wrappers have fewer instructions and ordinary word loads/stores. Packed-24 therefore carries a substantial instruction-count overhead in the most relevant delay-line operations. The full Rings CPU impact cannot be derived by multiplying these isolated counts: model mix, call frequency, cache/bus effects and target instruction timing all matter.

The instruction mnemonics and byte accesses are visible in the workflow artifact's `packed24_probe_pi32v2.s` and `float_probe_pi32v2.s`.

## Corrected memory projection

The earlier full C ABI diagnostic with float Rings and the two experimental full-quality Clouds buffers reported:

- POOL: 351,472 B used of 368,640 B; 17,168 B free.
- Ordinary RAM `.data + .bss`: 90,868 B used of 73,728 B; **17,140 B over capacity**.
- XIP overflow: **15,188 B**.

Packed-24 saves 24,576 B from the Rings Part stored in POOL. If all other placements remain identical, the *projected* POOL use becomes 326,896 B, leaving 41,744 B free. This is a projection from the previous float link report, not a new link.

**Important correction to the earlier estimate:** the prior response understated the ordinary-RAM problem and gave an incorrect projected POOL figure. The recorded baseline RAM usage is 90,868 B, not 58,100 B. Packed delay storage is placed in POOL, so it does not fix the 17,140 B ordinary-RAM overrun. It also does not fix the 15,188 B XIP overflow. No new firmware link was run for this audit.

The project safety reserves remain at least 4 KiB ordinary RAM and 8 KiB POOL. The projected POOL reserve would be healthy, but the current full C ABI layout still fails the ordinary-RAM and XIP constraints.

## Decision

- Packed-24 compiles with the actual PI32v2 compiler.
- Its target `rings::Part` size is confirmed at 85,808 B.
- It saves 24,576 B of POOL relative to float storage.
- It adds roughly 75–100% more instructions in the isolated Write, Hermite and Allpass operations.
- No reliable PI32v2 cycle-per-instruction timing table is available, and this experiment did not run on hardware.

**Do not replace production float delay lines yet.** Packed-24 remains a credible memory-saving option, but the generated-code overhead makes a measured hardware CPU test essential before integration. The ordinary-RAM and XIP constraints also need separate resolution.

## Scope

No production source, pinned submodule, linker script, live DSP route, or firmware image was changed. No firmware link, Harbor package, merge, or release was performed.
