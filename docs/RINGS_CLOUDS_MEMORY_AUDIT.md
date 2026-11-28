# Rings + Clouds FM-1 memory audit

Status: linker-map analysis only. This is not a DSP runtime test and does not claim the audio path is integrated.

## Measured target layout

Source: GitHub Actions run `46193599721`, linker diagnostics for the `FELUCCA_RIC=1` memory-diagnostic build.

| Allocation | Measured bytes | Region |
|---|---:|---|
| Rings `Part` (five-model instance) | 110,384 | POOL |
| Rings `Strummer` | 524 | POOL |
| Clouds `GranularProcessor` | 8,684 | POOL |
| Clouds large buffer | 86,144 | POOL |
| Clouds small buffer | 32,768 | ordinary BSS |
| Existing Felucca pool | 145,720 | POOL |
| Combined POOL use | 351,472 / 368,640 | POOL |
| Combined `.data + .bss` | 90,868 / 73,728 | ordinary RAM |

The combined diagnostic exceeds XIP by 15,188 bytes and ordinary RAM by 17,140 bytes. POOL has 17,168 bytes free, which is above the 8 KiB minimum but leaves little room for a further allocation.

The lean non-Rings build in the same workflow passed at 508,164 bytes of image, 61,220 bytes of ordinary RAM and 145,720 bytes of POOL.

## What the map tells us

- The Clouds small buffer is the main isolated ordinary-BSS allocation (32,768 bytes). Moving it to POOL would reduce ordinary RAM use to about 58,100 bytes, but would raise POOL use to about 384,240 bytes, exceeding the 368,640-byte region by about 15,600 bytes.
- The current engine-memory arena is `ENG_MEM_PART * NPART`: 12,888 bytes x 4 parts = 51,552 bytes in POOL. It is shared by memory-heavy legacy engines and is not four independent engine copies.
- The intended live instrument mapping is project Track 1 -> Rings and project Track 4 -> Drums. However, `NPART` and `NTRK` are deliberately still four in the runtime. The existing engine-memory claim/render paths have not yet been fully migrated to a two-live-part runtime.
- Therefore, shrinking the four-part engine-memory arena now would be unsafe: legacy runtime tracks 2 and 3 can still reach engine state paths. First complete and test the runtime part mapping and make inactive legacy tracks non-rendering, while preserving the frozen four-track project/protocol layout.

## Safe next sequence

1. Complete the runtime two-part mapping (Rings at live part 1, Drums at live part 2 / legacy project Track 4) without changing FUN1..FUN10 serialization.
2. Add host tests proving the two live parts render and inactive legacy parts cannot claim or access engine memory, including engine-switch and project-migration cases.
3. Only then size the engine-memory arena for the two actual live parts and verify all engine state users are bounded to those slots.
4. Move the Clouds small buffer into POOL only after the measured engine-memory saving creates sufficient POOL headroom; retain the 32 kHz / 16-bit buffer layout and do not shorten its recording duration as a workaround.
5. Re-run the target linker checks and require at least 4 KiB ordinary-RAM and 8 KiB POOL headroom. Address the separate 15,188-byte XIP overflow with measured size optimization, not reduced DSP fidelity.

## Important limitations

- The Rings/Clouds C ABI build currently retains and links the objects, buffers and processing entry points for measurement. The anchor does not construct or run the DSP.
- A successful standard FM-1 build or a compile-only DSP check is not evidence that Rings or Clouds are audible, meet interrupt timing, or work on physical hardware.
- No DSP fidelity, Rings model count, string capacity, natural decay, Clouds sample rate or sample format is being reduced by this audit.
