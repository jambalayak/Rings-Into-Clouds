# Rings + Clouds FM-1 memory audit

Status: linker-map analysis only. This is not a DSP runtime test and does not claim the audio path is integrated.

## Latest aggregate target measurements

Source: GitHub Actions run `50423368011` (workflow #1399), commit `8feed5d55f73f8344af8ea8ac68b6c5c31bddd28`. The workflow ran the Rings/Clouds linked diagnostic build (`FELUCCA_RIC=1`, Slicer excluded) and then a lean non-Rings comparison build.

| Measurement | Rings/Clouds linked diagnostic | Lean non-Rings build |
|---|---:|---:|
| Image size | 612,428 B | 483,076 B |
| Ordinary RAM `.data + .bss` | 59,416 / 73,728 B | 57,340 / 73,728 B |
| Ordinary RAM free | 14,312 B | 16,388 B |
| POOL used | 336,464 / 368,640 B | 145,720 / 368,640 B |
| POOL free | 32,176 B | 222,920 B |

The linked diagnostic image exceeds the application slot; this is expected for the memory-audit build and is not a firmware release image. The measured linked configuration retains 14,312 bytes of ordinary RAM and 32,176 bytes of POOL. Both exceed the project guardrails of 4 KiB ordinary RAM and 8 KiB POOL free.

The lean build is a comparison, not evidence that the linked Rings/Clouds DSP is executed or audible. The map and symbol/section reports were uploaded as the `rings-into-clouds-linker-diagnostics-8feed5d55f73f8344af8ea8ac68b6c5c31bddd28` artifact in the workflow.

These are aggregate measurements from the latest build. Do not treat them as a component-by-component reconciliation of the older allocation table below: that table came from a different workflow run/configuration. Use the uploaded linker map and symbol report for any per-object attribution.

## Earlier component allocation snapshot

Source: GitHub Actions run `46193599721`, linker diagnostics for the earlier `FELUCCA_RIC=1` memory-diagnostic build.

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

The older combined diagnostic exceeded ordinary RAM by 17,140 bytes and had 17,168 bytes of POOL free. Those figures are historical and should not be mixed with the latest aggregate snapshot.

## What the map tells us

- The Clouds small buffer was the main isolated ordinary-BSS allocation in the earlier map (32,768 bytes). Moving it to POOL would reduce ordinary RAM use, but must not be done without checking current map totals and POOL headroom.
- The current engine-memory arena is `ENG_MEM_PART * NPART`: 12,888 bytes x 4 parts = 51,552 bytes in POOL. It is shared by memory-heavy legacy engines and is not four independent engine copies.
- The intended live instrument mapping is project Track 1 -> Rings and project Track 4 -> Drums. However, `NPART` and `NTRK` are deliberately still four in the runtime. The existing engine-memory claim/render paths have not yet been fully migrated to a two-live-part runtime.
- Therefore, shrinking the four-part engine-memory arena now would be unsafe: legacy runtime tracks 2 and 3 can still reach engine state paths. First complete and test the runtime part mapping and make inactive legacy tracks non-rendering, while preserving the frozen four-track project/protocol layout.

## Safe next sequence

1. Complete the runtime two-part mapping (Rings at live part 1, Drums at live part 2 / legacy project Track 4) without changing FUN1..FUN10 serialization.
2. Add host tests proving the two live parts render and inactive legacy parts cannot claim or access engine memory, including engine-switch and project-migration cases.
3. Only then size the engine-memory arena for the two actual live parts and verify all engine state users are bounded to those slots.
4. Re-evaluate the Clouds small buffer placement against the latest map; retain the 32 kHz / 16-bit buffer layout and do not shorten its recording duration as a workaround.
5. Re-run the target linker checks and require at least 4 KiB ordinary-RAM and 8 KiB POOL headroom. Address XIP overflow with measured size optimization, not reduced DSP fidelity.

## Important limitations

- The Rings/Clouds C ABI build currently retains and links the objects, buffers and processing entry points for measurement. The anchor does not construct or run the DSP.
- A successful standard FM-1 build or a compile-only DSP check is not evidence that Rings or Clouds are audible, meet interrupt timing, or work on physical hardware.
- No DSP fidelity, Rings model count, string capacity, natural decay, Clouds sample rate or sample format is being reduced by this audit.
