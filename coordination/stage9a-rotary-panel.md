# Stage 9A — Eurorack rotary panel foundation (2026-12-27)

Design authority: Library FIRMWARE_HANDOVER.md v1, MASTER_DESIGN_SPEC.md v1 (design v1.2), NAVIGATION_MAP.md v1, IMPLEMENTATION_CHECKLIST.md v1; latest user scope excludes drum LFO modulation. Implementation authority: verified Stage 8G source 52c927f47c9869ff6bfc6168d05f072859e18257, Harbor-approved 8F recovery package. Stage 8G native pass but not packaged. Isolated feature/resonant-sky-locus-design-v12-rotary-panel branch. No DSP/storage/input mapping changes; no merge/release/flash/package.

| Requirement | Source | Status / evidence | Next |
|---|---|---|---|
| Two tracks, five Resonator models, Sky, one reverb, three drum kits | Prior overlays | Prior full Stage 8G CI, 8F Harbor approval | Verify UI audio identity |
| Midnight petrol/jade/lilac/champagne and rotary knobs | recovery/locus/ui/rotary_panel.inc, rotary_panel_profile.py | Implemented candidate, no mutable buffers, bounded per-tile redraw | Native/simulator capture review |
| Resonator relative layout | rotary_panel.inc | Large Frequency + Structure above three smaller Brightness/Damping/Position controls; model/voices status row | Verify exact geometry/readability on Harbor; no claim exact faceplate match |
| Four active controls, inactive faded, fixed banks | rotary_panel.inc | K1–K4 numbered where assigned; unused K tiles empty. Existing navigation encoder parameter assignments intentionally retained temporarily to preserve prior verified controls. | Separate bank/navigation migration and fixed inactive controls incl Sky/Orbiter; test all mappings |
| Modulation arcs | Existing DSP | Base marker stable; effective modulation arc not yet implemented | Read-only effective-value telemetry budget |
| Silver panel preference | none | Missing | Separate persistence and memory gate |
| HOME overview/Living Sky, startup | existing HOME and vis | Missing final contract; current navigation preserved | Separate navigation and visual passes |
| Real module animations, patchbay/mixer visuals | existing panels | Partial functionality, not final visual design | Incremental verified rendering |
| Drum LFO modulation | intentionally omitted | User decision | No unsupported drum controls |
| Memory | Stage 8G 4220 RAM, 8664 POOL | 124 RAM above floor; new renderer adds no static mutable buffers by design, native link pending | Require >=4096 RAM / >=8192 POOL |

Commits 4b90fec878e6379617a2f9c1302e06cbe82bd5b1 renderer, a1bf50bc0c2a5cdbd96be1287b854027a8fa7271 overlay, d87326ffc7d2a1f573edb4885e6833382f3495fa host capture/PCM tests, 4003402b4c0174bc47133c24337664ef11f818c3 native guard, 159954cc9bed91258b1577237bd66ee9eeac44dd CI. CI 52108692617 queued. Tests check actual 240x240 dial centers, K mapping and captures, prior audio traces and regressions, native reserve floors. Do not claim Harbor approval of new design before user test; hardware timing pending.

Initial CI 52108692617 / job 161126421028 failed at the interface fixture: all prior tests and Stage 8G exact audio comparison passed; test incorrectly presumed ALGO mapped frequency. Actual mapping SELECT=model, ALGO=polyphony, PRESET=frequency. No native link/capture gate reached. Refined isolated branch feature/resonant-sky-locus-design-v12-rotary-panel-refined from initial candidate; commits 009d1f8245700ec6f8b1fa166016bef6c6681ba2 dial labels/glyphs/tile spacing for actual 16px font, 3cd8d5a12d5aaaf7b399fa25d51a7334860fb592 corrected encoder and framebuffer fixture, 1da2b2c1234e265cf7d09712c283b095bb2c40fa standalone geometry tests, 54febbde2ca6fe588aa0092db134e81e27722df0 CI. Local GCC ASan/UBSan geometry PASS (leak detection disabled ptrace, no allocation); Python syntax PASS. Local clang unavailable, CI uses clang. Refined CI 52109276900 queued; no package or native claim yet.
