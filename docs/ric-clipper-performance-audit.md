# RESONANT SKY — Clipper-assisted performance isolation

Reference: isod89/clipper-fm1 at 7bc15a950a8b3fd51aec280514905448e4faaf1b.
This is a source audit, not a benchmark of Clipper hardware or Harbor. No
Clipper DSP is copied into Rings; its architectural techniques are evaluated
against the unchanged project owner renderer.

| Area | Clipper observation | RESONANT SKY decision |
|---|---|---|
| phys_dsp.c | Fixed-point block coefficients, 32x32 multiply, per-block divisions; 12 modes, shortened delay | Keep floating-point Rings and all model DSP. Use exact narrower integer arithmetic only for existing compact storage accounting. |
| phys_symp.c | Input-key cache for unchanged coefficient set; three strings, half-rate simplified loops | Do not port reduced strings, rates or filter. Cache only after proving all control, modulation, interpolation and reset dependencies; no such cache is enabled here. |
| eng_phys.c | Shared arena; 2 sympathetic/3 other voices | Keep existing per-lane model and four-voice policy. |
| audio.c / core.h | 256-frame DMA halves and overload shedding | Controlled 128/256 comparison only; default 128. Do not import voice shedding. |
| voice.c / cpu1.c | Explicit per-voice dual-core whitelist excludes PHYS | Do not assume Rings shared state is safe to parallelize. |
| tests/target_budget.py | Static loop/call/divide score, not cycles | Use target compiler output and executable host cases; incomplete FPU disassembly prevents exact cycles. |

## Tail accounting

The existing compact delay stores signed 16-bit codes. Each square is at
most 2^30; the difference between any pair is in [-2^30, 2^30].
Use two signed 32-bit multiplies and a signed 32-bit subtraction, then
convert the delta to the existing unsigned 64-bit rolling sum. This is
exact, not a new approximation or quantization. The full numeric
VoiceTailEnergy remains unchanged. VoiceTailDrained uses the same owner,
pending pluck, threshold (1e-10), and accumulation order; reject as soon
as any partial sum makes a drained decision impossible. NaN also rejects.
For modal state retain the original local subtotal grouping before adding the
excitation filter energy. No tail is shortened or skipped by elapsed time.
Check the new boolean against the original full energy oracle on every
held/released lane in the existing five-model host matrix.

## DMA isolation

The I2S sample rate is 24 MHz / 544 = 44,117.647 Hz; retain 32-frame control
blocks for both variants. 128 frames gives 2.9013 ms per half and 344.67
boundaries/s; 256 gives 5.8027 ms and 172.33 boundaries/s. DMA plus staging
consumes 3072 or 6144 bytes respectively, so the larger candidate costs
3072 bytes more RAM before any secondary footprint changes. Copy reserve
scales with size; per-block freshness checks, epoch validation and ACK
ordering stay the same. The host simulation executes the same production
poll function against deterministic modeled MMIO; identical ordered
131072-frame stream and hash required across sizes. Timings are host
simulation overhead, not PI32v2/phone throughput. The 256-frame build
requires the exclusive polled diagnostic and must meet the same minimum
4 KiB RAM and 8 KiB POOL reserves. Link-only; no package or release.
