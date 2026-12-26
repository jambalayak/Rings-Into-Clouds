# MODFM1 1.66 reference recovery — 2026-12-27

## Evidence and scope

- User: both newly built RESONANT SKY foundation/mono packages black screen, no sound in Harbor; original unmodified MODFM1 plays well.
- Packaging run [51953006879](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51953006879) succeeded, but runtime failed. Do not infer boot success from link or packaging success.
- Preserve recovery commit `9b355094088ab338b994dac88562f517e8c6e14b` and frozen integration `8f841efeb2ed8dce53ebdd6ce4bba8ae2f2015a7`; no changes to Rings DSP, protected branches or other workstreams.

## Exact reference provenance

Uploaded MODFM1.zip has a clean Git checkout at 883cb8adf8941c5fdb75cd874223b2c9809e35ae. It includes several prebuilt versions; the current release candidate is 1.66, committed at 9b6fe64d11b457f4946deb99d13274313fcc3221. Its bundled package SHA-256 independently matches the release README: 64ff04873c0c2495fecda1f78e2232cc05317a2f458846eaddbead46a4f84bb7. The exact user-tested MODFM1 package version/hash is not confirmed; use this candidate without claiming it is the tested binary.

| Input | Failed recovery | MODFM1 1.66 reference |
|---|---|---|
| fm1-base | 2d8ed748cdade582c65d9fc8d8cf17da4ddadec8 | 0a31f39f6cf4d263e34debda6ebf03375c799ffb |
| eurorack | 08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4 | f4cfa7697095a28d292bff758beb51deb49b5a86 |
| boot pack | not enabled | true |
| CPU2 | off | true, fallback true |
| USB audio | minimal | in and out enabled |

MODFM1's release README identifies newer panel setup and two flash parts (0x856014 and 0xB36014). This is a concrete platform mismatch, not proof of the cause of a Harbor black screen. The newer reference also has native C++ units, shim and allocator setup; do not substitute the previously custom math/archive workaround into the reference build.

## Gates

1. Reference host execution and original target compile/link including original loader, native packed boot checks and release identity (no new .fwsc).
2. Compare reference linked sizes, boot decoder, loader and startup configuration against failed builds; packed SRAM is a combined budget, not interchangeable with separate RAM/POOL. Report reference reserves without asserting project acceptance.
3. Only after reference compile passes and explicit new packaging authorization: rebuild the unchanged reference as a control, verify checksum/identity, then Harbor test. If control fails, stop and investigate packaging/emulator differences. If it passes, make one minimal platform app change at a time.
4. Restore playable dry Rings on the proven platform before integrating other models, polyphony, Clouds/Sky, Orbiter, Drums, or final UI. Preserve upstream DSP and compare PCM; no permanent quality reductions.

The previous packaging workflow must remain manual-only. No package creation, deployment or flash in the reference compile workflow.

## Verified reference CI result

[Workflow 52017038252](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52017038252), job 160832389178: all steps passed, including exact inputs, bundled checksum, original rack_host (all passed), hash-checked SDK, compile-only guard, target and loader link, FPU single-precision-only check, native boot decoder, register-access checks, release identity FM-1_78016600 and no generated .fwsc. App image 580612 B / 581564 B slot (952 B free), RAM 87028 / 98304 B (11276 free), POOL 334864 / 344064 B (9200 free), RAM code 3684 / 32768 B. Packed boot images 4616 -> 2152 B. Loader image 15976 B, OTA 13660 B; old failed builds loader image 9636 B, OTA 8340 B. This reference satisfies the project minimum RAM and POOL reserve floors but has almost no flash space; replace unrelated engine/features rather than append. These are link/build checks, not a verified byte-identical rebuilt package or test of the user's specific MODFM1 binary.

## Reproduced package — byte-identical release control

User explicitly authorized package creation. [Workflow 52018331928](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/52018331928), job 160836569875, build commit 5cf7bf49a6ba0ae7082e933f1df3082ded372d3e: all steps passed, original unmodified source and platform, host engine tests, packed boot, single-precision FPU, target, RAM/POOL reserves and package identity FM-1_78016600. Artifact 17940045527 downloaded and independently verified: ZIP SHA-256 4d66a948e5575388977a2c862b335fbb14984d8ee13fd1da7e2673bdf4d41eae. Extracted MODFM1-1.66-rebuilt-reference.fwsc 616816 B; SHA-256 64ff04873c0c2495fecda1f78e2232cc05317a2f458846eaddbead46a4f84bb7; local cmp against the uploaded source archive's bundled release and CI cmp both prove byte identity. RAM 11276 B spare, POOL 9200 B spare, flash 952 B spare. Manual-only safeguard restored at b85f38e84c2f04cd9d4f22c1a643865a1a7b7d75. No device flash or release publishing. Harbor runtime confirmation of this exact control binary remains the next gate.

## Harbor result — exact 1.66 release control fails startup

User reports black screen only for the rebuilt, byte-identical MODFM1 1.66 package. Therefore source modifications, build differences, and prior RESONANT SKY DSP are not necessary for this failure. The specific originally playable MODFM1 binary was not identified. Do not infer that the older original release fails or succeeds, nor that Harbor is the sole cause. The uploaded archive contains distinct original rack packages: firmware/packages/fm1rack.fwsc (f2be2a2c03c165c15506c8cba0288e75a9c39b4d2e22c57c67ef3daaeed78576), u57 (b4f8cc2dafea8418235675e1e990b31c4ddc01acd86f94f932c08deb263af453), u65 (726b1f99288dfdfc3eb164dadbcc511b19ab8cbd46f1a2cce0c1159cf479eac2), u66 (80ef9fe7b71c1c56eccfc14bbbaf957ccd145cf2302bbe61fe277b1d797ce6d4) and 1.66 (64ff04873c0c2495fecda1f78e2232cc05317a2f458846eaddbead46a4f84bb7). Older u57/u65/u66 release notes pin fm1-base 2d8ed74; u66 and 1.66 have closely related app versions but a different platform pin, loader, identity and package length (611496 versus 616816 B). Prioritize reopening the actual previously working firmware and exporting its Harbor report/hash; if unavailable, test the untouched bundled u66 as one targeted comparison. No new package builds or DSP changes until the runtime control is identified.

## Previously working path confirmed by user

User identifies exact original path `prebuilt/modfm1-1.66/fm1rack-1.66.fwsc` as previously working. Independently rematerialized the delivered Library revision (file_000000003eec91fa8be541d5795208d3), compared against CI package and archive original, all 616816 B with SHA-256 64ff04873c0c2495fecda1f78e2232cc05317a2f458846eaddbead46a4f84bb7 and local cmp equal. Delivery corruption and rebuilt binary differences are ruled out at saved-file level; actual Harbor import/hash/state not yet measured. Original exact basename fm1rack-1.66.fwsc copied unchanged from user archive and provided for controlled comparison (no build). Reopen previous working Harbor entry, report firmware hash and boot events, then compare original-name import only if necessary. Do not use u66 yet: user has identified 1.66 path. If same hash runs differently, investigate Harbor state/import naming/clock/compatibility, not DSP. No firmware changes or packages generated.

## Original-name import — visible UI, audio dropout alert

User reports original file does not work; screenshot 4771.png shows Harbor entry 543 (hash not visible), populated MODFM1 rack interface with REED EP and PLAITS/FILTER/CHORUS/REVERB, HOME selected, and Harbor alert “The sound drops out now and then. A larger audio buffer smooths it over but adds a little delay to the keys.” Indicator reads 20%. This is not a black screen at screenshot capture. The exact loaded hash, whether controls respond, whether sound is audible and whether startup is stable remain unconfirmed. Do not conflate audio dropout warning with a demonstrated DSP or compiler fault. Recommended controlled test: leave firmware unchanged, accept Harbor's larger-buffer option once, keep the app foreground, play a few notes and export a health report showing hash, actual buffer and clock, dropped-frame deltas and xruns. Compare original firmware on desktop emulator if needed; only resume code changes after runtime behaviour is isolated.

## Original MODFM1 runtime clarification — UI/controls working, no audio

User confirms “Everything works but no sound” for original-name MODFM1 test. This supersedes black-screen classification for the current run; responsive UI and controls are confirmed, audible output fails. No evidence yet whether larger Harbor buffer was accepted or whether the same-session audio route works with another firmware. Next gate: compare known previously audible LOOM-8 or another working firmware in the same Harbor session, same phone speaker and master settings; if both silent investigate Harbor output/route, if only MODFM1 silent compare exact hash and desktop playback then isolate MODFM1 output/CPU2/USB/DAC infrastructure without changing synthesis. Obtain Harbor health report with package SHA, clocks, drops, xruns and events. Do not clear saved data or flash; no new build authorized or needed for this test.
