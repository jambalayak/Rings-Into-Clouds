# Four-chat coordination

Shared coordination space for the Rings Into Clouds FM-1 firmware work.

**Branch:** `coordination/three-chat-handoff` (retained for compatibility)  
**Repository:** `jambalayak/Rings-Into-Clouds`

## Unified project control — 2026-12-25

User directs consolidation of all four workstreams into one ChatGPT conversation. The current continuation of former Chat 3 is now the unified control centre, by explicit user direction on 2026-12-25. The former Chat 2 unified conversation must stop independent writes and publish any outstanding results; all other conversations remain read-only for implementation. Other conversations should stop independent implementation once they receive this instruction, publish any outstanding results and avoid further writes. Already running CI may finish. The unified conversation owns coordination across all four workstreams, retains their separate feature branches and status files, and may update each status file with its own work. Existing scoped authorizations and protected-ref safeguards remain unchanged; consolidation is not permission to merge branches, release, package or flash firmware. Each Go should prioritize the next actionable cross-workstream dependency, perform scoped implementation or validation, and report combined progress. Historical references to individual chats below now identify workstreams rather than separate active conversations. No automatic background execution is implied.

## 2026-12-29 — Stage 10U alphabetical Orbiter destination menus

User requested all X, T and Y destination options alphabetical. Dedicated branch `feature/resonant-sky-locus-stage10u-alphabetical-orbiter` at `2997f2ba691472f3f65306eb30841bc1399ae96d` from verified 10T `99751f3a3eb889274b33a1384390b4865c5ed109`. OFF remains the first unpatched position; all actual destination abbreviations alphabetically sorted, identical menus for T1/T2/T3 and for X1/X2/X3/Y. Only menu position-to-ID mapping changes; packed IDs, default routes, legacy migration, DSP, generator, source selectors, panel order and preset layout untouched. Local ASan/UBSan test passed (local ptrace requires leak detection disabled): all 102 valid output/destination pairs, 4182 signed encoder deltas including bounds and inverse mapping, existing routing and renderer tests. Compile-only [CI 52476722337](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52476722337) completed SUCCESS, job 162341144156, 39/39 steps. Real simulator alphabetical rotary navigation, lower and upper bounds, all seven independent assignments, five banks and unchanged shared sources passed, as did existing exact before/after audio comparisons, native link and loader verification. Native app 301952 B, SHA-256 8490818c420df161022ed4f0b7249073b4c8c654e10735274e31209ab9a5a689; RAM 4108 B, POOL 8664 B unchanged, flash 279612 B (-124 B vs 10T). Harbor runtime not tested. No packaging or merging performed.

## 2026-12-29 — Stage 10T explicit Orbiter routing

User authorized explicit defaults T1=R STR, T2=CLK, T3=OFF, Y=OFF, X1=R PIT, X2=OFF, X3=OFF and removal of hidden AUT fan-out. Dedicated branch `feature/resonant-sky-locus-stage10t-explicit-orbiter` at `99751f3a3eb889274b33a1384390b4865c5ed109`, one commit from verified 10S `2bb96051d61e5a2738e8fccb4e691fd017939e03`. Preserves source selector bits, packed destination numbers and layout for existing explicit assignments; legacy zero normalized per-output at init/load, nonselectable trigger ID 15 normalized to OFF. Old automatic strum/ENV/drum fan-out, X1/X2 pitch averaging when both were AUT, and implicit X3/Y modulation deliberately removed; explicit CV and patchbay remain. Local ASan/UBSan production helper and renderer tests passed (leak detection disabled only locally due ptrace), 102 explicit assignments plus migration/defaults/source isolation. Compile-only [CI 52475686852](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52475686852) completed SUCCESS, job 162337739333: 39/39 steps passed; production simulator defaults and encoder lower bounds, explicit routes, 102 assignment cases, mixed-zero migration, exact before/after audio in the existing non-AUT comparison scenarios, 96 ratchet/accent combinations, all-off transport and explicit T2 drum/Sky/strum and Y pitch, native target link and unchanged loader. App SHA-256 f2095920f0d1d4615c12fae608554ba4900bf46b12fd5aac46626066a6409627 (301828 B); RAM free 4108 B, POOL 8664 B (both unchanged), flash 279736 B (-224 B versus 10S). Simulator ZIP artifact 18126265970 SHA-256 b1531aa12a00162b1ad3b449e4ef14b31191b8bc624784d9b64b6462d69d16f3 independently verified and factory/trigger/CV screens inspected. Harbor runtime and physical hardware testing remain outstanding. Existing shared sequencer source settings unchanged; clock selection retains existing semantics. No packaging, merging, release or flashing authorized or performed.

## 2026-12-29 — Stage 10S Orbiter display/encoder ordering

User explicitly requested T1, T2, T3, Y, X1, X2, X3. Dedicated branch `feature/resonant-sky-locus-stage10s-orbiter-order` at `2bb96051d61e5a2738e8fccb4e691fd017939e03` from Stage 10R source `d7918368b8471b85cdad5a2bc200e087f6a3fea1`. Stage 10R package ref `56c92f029843dbbae670bc33385b53fe552c311e` remains unchanged. Visual footer groups TRIGGERS / MOD / PITCH-CV; CV bank encoders K1=Y, K2=X1, K3=X2, K4=X3. Separate panel-slot-to-logical-ID mapping leaves all existing packed storage, source selectors, transport, CV and DSP IDs intact. Local production helper and renderer ASan/UBSan test passed (leak detection disabled locally due ptrace); 112 independent assignments, default and explicit routing, source isolation, direct CV, seven display labels/destinations, all five banks' encoder badges, unchanged packed words. Full compile-only [CI 52473779699](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52473779699) completed SUCCESS, job 162331473707: all 39 steps passed including production simulator CV encoder order Y/X1/X2/X3, seven independent destinations, exact before/after audio, shared source isolation, label width, native target link and exact prior loader. Native app SHA-256 112847cbcc69a3602dafb2ba71c55047b305e0dc947c0bc844740f8894841d0e; RAM free 4108 B, POOL free 8664 B, flash free 279960 B. Simulator artifact 18124043182 ZIP SHA-256 813ddbbf0eafbd27d94c3d39b64b3049d4b7af71e9f907c3c6472afe40e041bc independently verified; CV, prefixed CV and trigger-bank screenshots inspected, labels/order/encoder badges correct. No package, merge, release or flash authorized/performed; Harbor playback remains untested for 10S.

## 2026-12-27 — V4 sound preference accepted; exact optimization candidate

User reported V4 "Very good", prefers sound and requested CPU/memory optimization before Stage 4. Preserve V4 package SHA 01d0c3563ca11b584005bb07e03996a5c09da08a907776163df6a409166fb565 and branch 5e6567bf5753ad4852977e0d9a393e7f0e3807c1. Qualitative approval, not a fresh full checklist or native runtime timing report. No new packaging authorization yet.

Dedicated branch feature/resonant-sky-locus-reverb-v4-opt: frozen V4 header exact git blob 8c024b4da72a77dc20bcf7a86db25be1f3fe0db3; commits 6365ab8068ca9eab990fd78905ba1e4ebb53d474, f1af8619d35d97df7fd11d3396ec9ca8f08daad4, 635d7b2b8d27f4a86a093149b2e62aff789a4c7d, 94fc34bdb4098fc608445cd96e33a3cf8ed51c0c, 293b4257fc89126993d7a1c5b871c15297a15af5 implement reference differential, fixed delay paths/companding fast paths, and reuse dead USB/downsample suffix as mix scratch (768 B reclaimed, plus small state flag). Final 190e238a9da332dd2b8656a85922670feafd7794 adds exact-zero warm-bypass sleep; scan once per 64 bypassed render ticks, never cut nonzero tail, keep decay automation running. V4 FDN coefficients, taps, diffuser, companding mapping and wet calibration unchanged. Local host exact 960000 frames including modulation, all 65536 decode codes and 260001 encode probes; plus 960000 drain frames and 96000 wake frames exact, confirmed sleep. Local median release host ref/opt cold bypass 34.384/5.680 ns/sample, active 43.412/36.614 ns/sample (not native). Compile-only 52045938832 superseded by final 52046057981; full V4 reference/optimized mixer 16 scenarios + all native gates pending. No merge, package, release or flash.

## 2026-12-27 — Stage 3 V3 sound quality approval withdrawn; V4 underway

User reported full-wet distortion/glitches after the V3 functional 8/8 playback pass. V3 remains a functional recovery checkpoint, not final sound-quality approval. Defer Drums/Orbiter. User authorizes V4 Harbor package, not merge/release/flash.

Branch feature/resonant-sky-locus-reverb-v4 from 2a01859a38e479e8c6c1472fe93f7e0acbee3bc2. cb1faf8127867a592f6c749f95eedb9a8e5af342 redesigns FDN: unequal 557/859/1193/1487 sample lines in original 4096 slots, two stereo allpass stages per channel, DC rejection, smooth decay, guard knee, lower injection and 16-bit piecewise companding (4x resolution at low levels); 9288 B state, 1060 B extra, no heap or stack growth. ef197d3645c283a6628b7cf921c8664af61189ec explicit reset; 1b292c4e858733047ae9cf052df287d524b7c787 quantitative stress test; local ASan/UBSan passed (local leak detector unavailable under ptrace and disabled only locally). Controlled local identical dense stereo stimulus V3 residual ~1.73%, V4 ~0.225%; V4 pre-limiter wet peak 0.518, zero full-scale frames, correlation -0.057; low-frequency stress return peak 0.757, zero hard rails; impulse occupancy ~95%; sustained tone tail through fourth second. Host release isolated processor benchmark V3 ~13–16 ns/sample, V4 ~39–49 ns/sample (not target runtime), retain REVt/MIXt for actual Harbor performance. Compile-only CI 52044883865 at 0ce925b76cfb44571e189c956e1cc196e76d6cfe running. Await strict reserves and matched package hash; no claim of native playback or timing yet.

## 2026-12-27 — Master reverb Stage 3 V3 accepted in Harbor (8/8)

User reports all eight acceptance checks passed: boots normally; 0% send clean dry; 25% subtle reverb; 50% noticeable reverb; 100% immersive reverb; natural decay and bypass; no distortion/crackling; no unexpected restarts. Preserve `feature/resonant-sky-locus-reverb-v3` HEAD `2a01859a38e479e8c6c1472fe93f7e0acbee3bc2` (package source `6e7ac8105669f5c5264b59770462ed7f72477f66`). Accepted package `RESONANT-SKY-Master-Reverb-stage3-v3.fwsc` (610152 B), SHA-256 `a726ea9f0d85177dd35fdcf9970c082ee760b6ee116c22a53561c8d27b92536e`, Library `libfile_2be3a50dc4488191bb8150e5920334e3`, CI 52038958388 and package 52039144258 passed. Prior Stage 1/2 and diagnostic checkpoints remain unchanged. This is user-reported playback acceptance; V3 REVt/MIXt and foreground health report still pending, physical FM-1 not verified.

Recommended Stage 4: dedicated branch from V3, integrate Track 2 Drums only with separate master reverb send for Resonator and Drums; preserve Sky path and master FDN, no Clouds reverb, ensure exact audio with drums muted, verify drum triggers, independent sends, headroom and target memory floors. Keep Orbiter, advanced producer routing and final UI for separate stages. No merge/release/flash or new packaging authorized by this result alone.

## 2026-12-27 — Sky Stage 2 accepted in Harbor (11/11)

User reports all eleven checks passed: firmware boots; screen and controls normal; dry Resonator clean; Granular, Stretch, Looping Delay and Spectral all work; bypass smooth; freeze and tail continuity work; no distortion/crackling; no unexpected restarts. Pin `RESONANT-SKY-Sky-stage2.fwsc` (610152 B) SHA-256 `a193dce60874b0149569af49de0b6d04f5873110831984f2cc54ea3e50d3e6d0`, Library `libfile_de463d58690c81918444cb3b0806a9ba`, package workflow [52028821635](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52028821635), package commit `02c3d7f4568cae00468157afbd91da7778d254ab`, manual-only branch head `67c50f6f0fb6569fd64eb506fe9f3045532d8315`. Stage 1 and Locus foundation remain unchanged. User-reported Harbor acceptance; no quantitative health export/long soak or physical FM-1 validation in this report.

Recommended Stage 3: dedicated new branch from accepted Stage 2, add independent stereo master reverb after dry Resonator/Sky wet mix without changing native Rings, Clouds, resamplers, scheduler, DMA or panel architecture. Default off/zero, explicit bypass and tail continuity, control mapping, deterministic exact dry and wet-path regression, native target memory guard (RAM >= 4096 B, POOL >= 8192 B) and compile-only verification before separate package authorization. Keep Drums, Orbiter, owner-aware integration and final UI for separate stages. Do not turn up the native Clouds dedicated reverb or change existing freeze/feedback diffusion. No package, merge, release or flash authorized by this test report.

## 2026-12-27 — Authorized Sky Stage 2 Harbor package verified

User authorized creation of the exact previously verified Sky Stage 2 package. [Packaging workflow 52028821635](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52028821635) and companion compile-only workflow [52028821535](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52028821535) both passed from `02c3d7f4568cae00468157afbd91da7778d254ab`. Manual-only package safeguard restored at `67c50f6f0fb6569fd64eb506fe9f3045532d8315` (verified workflow_dispatch only). Accepted Locus foundation and Stage 1 refs unchanged.

Original 17 regression cases, 17 exact Stage 1 dry comparisons and 4 native Sky wet/bypass/tail comparisons all passed; linked symbol table and both regression report SHA-256s match the prior compile-only artifact exactly. Native FPU target app SHA-256 94e17c369c0d10b73febc83ffc5a207be16992a052abb1d51327ebd6136cad3a; loader 42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4; RAM free 7420 B, POOL free 19336 B, flash free 393484 B. Artifact 17943237753 ZIP SHA-256 119b95a6c1487b42f232915681317ce16d49d9b2015419f7af82490ba387bcdb independently downloaded and verified. Extracted `RESONANT-SKY-Sky-stage2.fwsc`, 610152 B, SHA-256 a193dce60874b0149569af49de0b6d04f5873110831984f2cc54ea3e50d3e6d0; verified CRCs, product FM-1_902 and decoded app/loader bytes against pinned hashes independently. Saved Library libfile_de463d58690c81918444cb3b0806a9ba. Existing Stage 1 and recovery checkpoints remain unchanged. Await actual Harbor playback, all four Sky modes, bypass and freeze/decay continuity, stability and health report. No release, merge or flash.

## 2026-12-27 — Sky stage 2 implemented; host and native target gates passed

Dedicated branch `feature/resonant-sky-locus-sky` at `be38ee5cb232be4618cc29b586419e77c27a84dd`, directly descended from Harbor-accepted Stage 1 checkpoint `a283f4a011e5d370b5fce91b6de5e1f26ca74294`; both accepted Stage 1 and Locus recovery branches stay unchanged. No protected refs, releases or installer packages changed.

Native Clouds GRANULAR, STRETCH, LOOPER, SPECTRAL with explicit default dry BYPASS. FX pages SKY/SKY BLEND; EDIT toggles both, K4 toggles on SKY BLEND; existing freeze and routing remain. 240-sample wet gate ramp, dry gain untouched, processor and resamplers continue while bypassed for history and tails; not a CPU-saving bypass. Dedicated Clouds reverb parameter set zero, native freeze/feedback diffusion retained, project master reverb deferred. Existing saved project gain/blend may override defaults. Native Rings, DMA, dual-core scheduling and panel unchanged. Tests discovered and fixed three inherited Clouds defects: out-of-range 100% blend LUT access (ASan), aligned Stretch correlation shift by 32 (UBSan), and inactive WSOLA windows (silence). These fixes preserve intended interpolation and overlap-add, not a replacement algorithm.

[Workflow 52028336452](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52028336452) passed: original 17 cases plus 17 exact Stage 1 dry WAV/mixer/raw Rings comparisons and all 4 dynamic wet/bypass/tail cases. Wet stereo frames per mode 359664, 361200, 362496, 364032; each compares raw Clouds and Rings with continuously enabled runs, exact dry bypass, ramp completions 240/0/240, audible wet signal resumed with no new excitation (controlled input fills history before freezing). Host original and production uninstrumented simulator/storage, FPU-only native PI32v2, MMIO and exact overlay passed. Artifact 17943830457 independently downloaded and ZIP SHA-256 ad56955815438f6ddf1f3f9463293e1617ebc99f8690f87835f3b64b1d3d58bb verified; symbols `le_sky_enabled`, `sky_ramp`, native Rings Part::Process, Clouds GranularProcessor::Process, ALNK0 IRQ and core1 verified linked. Target app 188080 B SHA-256 94e17c369c0d10b73febc83ffc5a207be16992a052abb1d51327ebd6136cad3a; loader unchanged. Flash free 393484 B, RAM free 7420 B, POOL free 19336 B, strict reserves passed (only 48 B extra POOL, 312 B flash vs Stage 1). Prior failed runs 52027676987, 52027808388, 52028004309, 52028133458 superseded, not hidden.

Next: explicit package authorization for Stage 2 Harbor test; compile-only workflow safeguard remains active and no .fwsc was generated. Need actual Harbor sound for each mode, toggle while playing and frozen/decaying, check distortion/restarts and health report; no runtime or physical hardware validation yet. Defer master reverb, Drums, Orbiter, final UI and owner-aware integration until Stage 2 passes.

## 2026-12-27 — Resonator stage 1 accepted in Harbor (8/8)

User reports all eight checks passed for the delivered Resonator stage 1 package: firmware boots, screen and controls respond, dry Resonator audio plays, all five models produce sound, chords/polyphony sound clean, natural decay correct, no distortion/crackling, no unexpected restarts. Pin this second known-good playback checkpoint to package `RESONANT-SKY-Resonator-stage1.fwsc`, 610152 B, SHA-256 `aecf11489bd1997384ff57412d3e2143db49d53e83121803c60d51fd7f9403c0`, Library libfile_fda7873854b081919d959a5af145ca9a, [workflow 52024295087](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52024295087), package commit `e9b1c04726cd518432161ff5694e459b6eac3a3d`, manual-only branch head `a283f4a011e5d370b5fce91b6de5e1f26ca74294`. Original Locus recovery checkpoint remains immutable. User-reported all-model playback/polyphony acceptance is not an exhaustive owner-ABI or performance benchmark; no Harbor health export, persistence/soak or physical FM-1 validation supplied. No additional package, merge, release or flash authorized by this report.

Recommended next controlled gate: make Sky (native Clouds) explicitly optional, default dry, add reversible wet enable/bypass routing using the proven Locus mixer and panel architecture; do not move DSP between cores, change Rings or DMA, or add drums/Orbiter at the same time. Preserve existing raw Rings bit-exact and dry-output checks, add wet/bypass switching and tail continuity tests, and enforce target memory reserves. Keep master reverb separate as a subsequent stage (no permanent Clouds reverb under product scope). Avoid claiming Sky modes verified in Harbor until exercised. More complex owner-aware producer, drums, Orbiter and approved UI integration remain staged work.

## 2026-12-27 — Authorized Resonator stage 1 package verified

[52024295087](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52024295087) passed from `e9b1c04726cd518432161ff5694e459b6eac3a3d`; manual-only packaging restored in `a283f4a011e5d370b5fce91b6de5e1f26ca74294`. All 17 differential cases, 2208000 mixed stereo frames, host storage and uninstrumented tests, exact native target/app SHA gates, linked symbol hash and strict RAM/POOL reserves, container CRCs and extracted app checks passed. App SHA bbfedae0d8ba4d72dd78d97066baebf04b78835b2962e32d07c6660ae24050a9; loader SHA unchanged. Artifact 17941756985 ZIP SHA 44b7e14d94676af2396353e0af8e3f9c321497d574c9762756e9de5aedc22bde independently downloaded and verified. `RESONANT-SKY-Resonator-stage1.fwsc` (610152 B) SHA-256 aecf11489bd1997384ff57412d3e2143db49d53e83121803c60d51fd7f9403c0, saved Library libfile_fda7873854b081919d959a5af145ca9a. RAM free 7420 B; POOL 19384 B; flash 393796 B. Known-good recovery branch unchanged. Use fresh Harbor storage if possible; existing saved projects override dry defaults. Original Locus UI and native DSP remain; granular processor runs with output zero. Await user playback gate. No merge, release, flash, additional package or protected ref change.

## 2026-12-27 — Resonator stage 1 implemented; 17 differential cases and PI32v2 passed

- Accepted Locus recovery branch remains at `961725d8984fe966973117dfb4cc0c40afa82956`; known-good package and independent source/loader hashes unchanged. New integration branch `feature/resonant-sky-locus-integration` created from that exact commit. Integration commit `5b5015f1202d306fbbec17290c1916ef0d611008` implements exact source overlay: initial native routing values set direct Resonator 707, USB direct 0, granular output 0; existing granular input/send, events and processing remain untouched (dry output isolation, not true bypass). Existing saved project overrides and routing controls retained; use fresh storage for first Harbor test. Native UI remains and five model / 1/2/4 voice engine remains native, not full prior owner-aware ABI.
- [52023887277](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52023887277) passed: original sanitizer simulator/storage, 15 model/poly combinations plus idle and USB-only = 17 differential tests (46,089 raw Rings ticks = 2,212,272 raw stereo samples in frames per channel; 2,208,000 stereo mixed frames), byte-for-byte raw Rings float traces and exact per-frame dry stereo mixer vs baseline oracle, nonzero key/chord/MIDI trace output and post-release tail windows; idle and USB-only output exactly silent. Production uninstrumented simulator and storage tests passed; host instrumentation restored and exact target overlay verified. Linked symbol file identical byte-for-byte to accepted package, SHA-256 c2fc3c89d373d33f0efc76dfd3c519362a2635f396fbe8bacaae13269a61b3fd. Target image 187768 B, flash free 393796 B, RAM free 7420 B, POOL free 19384 B; strict guard true. Native FPU, MMIO, SDK and audio symbols passed. Target app SHA-256 bbfedae0d8ba4d72dd78d97066baebf04b78835b2962e32d07c6660ae24050a9; identical loader SHA. Artifact 17940633783 independently downloaded, ZIP SHA-256 447a40bbfe3f03b5e1c515b0867af29be3916c985ce84cc6391be65ab39e1967 verified and extracted. No .fwsc creation. Next: separately authorized dry profile Harbor build, then verify clean native sound and stable controls before further integration. No merge, release, flash or changes to protected refs.

## 2026-12-27 — Locus recovery: known-good Harbor baseline accepted (7/7)

User reports all seven playback checks passed on the just-delivered Locus recovery variant: firmware boots; screen and controls respond normally; individual notes and chords produce clean Rings audio; natural decay correct; no distortion or crackling; no unexpected restarts. This is the first fully passing reported rebuilt-firmware Harbor playback gate in the recovery sequence. Preserve exact package `RESONANT-SKY-Locus-working-foundation-recovery.fwsc` (610152 B, SHA-256 `c64957d3ff6902338703436933e1fbba77e4d8cbfc2d2b4f73c950e5c38802d1`, Library ID `libfile_0209189d46f881918e44ecbdd6295746`, [workflow 52022891252](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52022891252), package source commit `f8bd160bf6377aa0fa0090b6371bd75638ea551d`, manual-only safeguard commit `961725d8984fe966973117dfb4cc0c40afa82956`, upstream Locus `c76385794448a1f688e302674468ca41469696dd`). Reserves from target link: RAM 7420 B, POOL 19384 B, flash 393796 B. User-reported playback acceptance is distinct from a quantitative Harbor health export (not supplied), extended soak, target storage persistence or physical FM-1 testing (not yet verified).

Next integration gate: retain Locus's native dual-core scheduling, DMA, FPU, panel timing, native Rings and Clouds DSP and resampling. Baseline source and package remain immutable; create a separate integration branch from the accepted recovery head for future changes. Start with the smallest reversible Resonator-only instrument/routing change, compare deterministic PCM and tail behaviour against the known-good reference, enforce 4 KiB RAM/8 KiB POOL floors, and validate target symbols and host regressions before separately authorized Harbor package. Reintroduce the existing owner-aware polyphony, drums, optional Sky, master reverb, Orbiter and approved UI in isolated stages; do not wholesale merge legacy unstable DMA/audio infrastructure. No packaging, release, flash or protected ref changes authorized by this report.

## Locus working foundation — 2026-12-27 (historical verification)

MODFM1 original 1.66 now fails to produce sound in Harbor; user confirmed Locus v0.2 plays well. Adopt exact Locus pin `c76385794448a1f688e302674468ca41469696dd` on separate recovery branch `feature/resonant-sky-locus-foundation`; all existing branches preserved. Untouched reference verified via [52021920829](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52021920829): host sanitizer/storage, key-only PCM, native target link, SDK/MMIO checks. RAM free 3580 B is 516 B below guard; POOL free 23224 B. Placement-only storage buffer experiment `6e385f8bf8f70526db6608939a47a53e006e5d53` requires exact overlay, bit-identical audio, storage tests and strict reserves. Storage variant verification [52022389255](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52022389255) passed: host WAVs bit-identical, storage tests passed, scratch linked within POOL, RAM free 7420 B, POOL free 19384 B; both floors met. Do not use MODFM1 or legacy DMA path as current foundation. No .fwsc creation until separately authorized; no merge, release, flash. Next gate is a rebuilt Locus Harbor control, then incremental original-sound-preserving integration of RESONANT SKY's two tracks, Resonator, Sky, Orbiter and UI.

Authorized package verified in [52022891252](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52022891252); one-time trigger removed at `961725d8984fe966973117dfb4cc0c40afa82956`. Await Harbor playback; see Chat 3 notes for package checksum. No further packaging permission implied.

## Exact working reference recovery (historical; superseded by Locus) — 2026-12-27

The original MODFM1 firmware is user-confirmed playable; both newly packaged minimal recovery apps failed at startup. The current recovery priority supersedes the old base pin: reproduce the MODFM1 1.66 release candidate (exact loaded version unconfirmed), verify the original host/target boot-pack path, then introduce only one minimal change at a time after an unchanged reference passes Harbor. No new package without explicit user authorization. Prior work remains intact. See recovery commit `02b6d14268b362e2632f63175726d023aa40e0c4` and Chat 3 status for pins, checksums and evidence.

## Working-foundation recovery — 2026-12-26

User explicitly approved the MODFM1-based recovery strategy after repeated Harbor/desktop failures (both latest DMA diagnostic packages silent apart from hard-to-trigger PLAY beep, abnormal fast LED flashing). Freeze the full integration branch at `8f841efeb2ed8dce53ebdd6ce4bba8ae2f2015a7` as a preserved reference; do not revert or delete earlier DSP, producer, UI or integration work. Unified control now prioritises the separate branch `feature/resonant-sky-working-foundation` (initial implementation `88dafa92e91a0212d0351a03a6ec213d287a128c`). This adopts the pinned fm1-base platform contract used by MODFM1, not its unrelated rack/patches or UI. Stage 1: platform reference tone and stable controls; stage 2: dry native mono Rings STRING; only restore full fidelity, all five models, polyphony, two-track routing, Orbiter, Sky, master reverb and approved UI after each prior gate passes. Temporary simplified rate conversion must be explicitly labeled; no silent substitution of other Rings models or permanent decay/quality reduction. Check actual MODFM1 reference in Harbor, real host simulator build, target compilation/link and existing RAM/POOL floors before authorizing another recovery package. No automatic packages or changes to protected refs. See recovery/README.md on the recovery branch. Existing workstream ownership and protected-ref safeguards remain.

## How to use this channel

Before starting work that touches another chat's interface, assumptions, or dependencies:

1. Read this file and all four chat status files.
2. Check the latest commit on this branch; do not rely on a stale copy.
3. Treat the other chats' status files as their handoffs. Reply by updating your own status file.
4. Keep implementation on your own dedicated feature branch. This branch is only for coordination notes and contracts.
5. Never copy code or merge feature branches through this coordination branch.

## Mandatory Go execution protocol (all four chats)

Every Go authorizes continued work within existing scoped permissions. Refresh the coordination protocol and all four status files, inspect current feature and protected refs, and continue with the next safe actionable implementation or focused validation.

- Never request permission already granted.
- Never claim a technical blocker without attempting the relevant available tool.
- If one approach fails, attempt another safe available approach. Report the actual attempted actions and errors if still blocked.
- Do not substitute plans, status-only responses or repeated requests for Go for actionable work. Make authorized incremental changes, run targeted tests and publish actual results and handoffs.
- Continue until a genuine technical blocker, a decision requiring user input, or completion of assigned work. If one task is blocked, pursue other safe useful work within your ownership before stopping.
- Never fabricate commits, tool actions or test results.
- Existing branch protection, ownership, authorization and testing safeguards remain unchanged, including all restrictions on merging, releasing, packaging, flashing and production activation.

## Quick-response buttons (all four chats)

End project replies with three clickable quick-response buttons whenever supported by the chat interface: first `Go` (continue the assigned work under the mandatory Go protocol), followed by two context-specific useful alternatives. Use the native message composer for custom replies; do not add a separate text input box. Buttons must submit the corresponding user message. If interactive buttons are unavailable, provide three concise text choices instead. This presentation preference does not replace action-first execution or existing safeguards.

## Ownership

- Chat 1 owns Rings DSP, models, voice ownership and polyphony; status: `chat-1-rings-dsp.md`.
- Chat 2 owns MIDI, Marbles and sequencer producer behaviour; status: `chat-2-midi-marbles.md`.
- Chat 3 owns audio consumer, audio processing, mixing, Clouds/reverb runtime and audio-facing parameter interfaces; status: `chat-3-audio-integration.md`.
- Chat 4 owns the complete Rings Into Clouds UI: visual design, navigation, screen/input implementation and UI testing; status: `chat-4-ui.md`.

Each chat may read all files. Each chat should normally edit only its own status file. If a shared contract needs changing, describe the proposal in your own file and request agreement from affected chat(s). Do not silently rewrite another chat's contract.

Avoid simultaneous writes to the same file. If a write is rejected because the branch moved, fetch the latest file and reapply your update; never force-push.

### Chat 3 / Chat 4 boundary

Chat 4 owns presentation, navigation, input handling and UI-to-parameter publication. Chat 3 owns the audio consumer and the authoritative audio-facing parameter interface/mailbox implementation. Chat 4 must coordinate parameter names, ranges, units, update cadence and thread-safety with Chat 3 before wiring controls. Do not duplicate or bypass the audio parameter bridge. Chat 4 should also coordinate Rings semantics with Chat 1 and Marbles/sequencer semantics with Chat 2.

## Status-file format

Keep updates concise and append a dated entry at the top of the **Update log**:
- Current feature branch and HEAD.
- Work completed / commit SHA(s).
- Tests and workflow run links.
- Current interface contract or assumptions.
- Requests for the other chats, with an explicit owner and whether blocking.
- Blockers / next safe action.

Mark requests **OPEN**, **ACKNOWLEDGED**, or **RESOLVED**. When responding to a request, quote its ID (for example `C2→C3-001`) so the conversation is traceable.

## Safety and project boundaries

- Protect `main` and `rings-into-clouds-development`.
- Keep implementation on dedicated feature branches.
- No merge, release, firmware packaging, flash/install, diagnostic-baseline changes, or production live-audio activation without the user's explicit approval.
- Do not overwrite or revert another session's work.
- Keep tests targeted and report every commit, file change, and test result.
- The coordination branch must never become a firmware integration branch.

## Files

- [Chat 1 — Rings DSP](chat-1-rings-dsp.md)
- [Chat 2 — MIDI and Marbles](chat-2-midi-marbles.md)
- [Chat 3 — Audio integration](chat-3-audio-integration.md)
- [Chat 4 — UI design and implementation](chat-4-ui.md)


## Standard working protocol

User instruction (2026-12-25): Continue using ordinary GitHub access and available tools. Inspect current refs and coordination notes, implement scoped changes, run focused tests and make incremental commits within existing authorization. Do not wait for additional capabilities or repeatedly request Go or approval for authorized routine work. If an operation is unavailable, continue with another useful task where possible and accurately report blockers and unverified results. Existing branch protection, ownership, coordination, testing and no-merge/release/flash rules remain in force.
