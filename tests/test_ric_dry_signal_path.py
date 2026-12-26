"""Source-level guards for the isolated dry Rings diagnostic.

Run: python3 -m unittest discover -s tests -p test_ric_dry_signal_path.py
These guards do not substitute for target compilation or audible Harbor tests.
"""
from pathlib import Path
import unittest

SRC = Path(__file__).resolve().parents[1] / "firmware" / "src"

class DrySignalPath(unittest.TestCase):
    def test_keyboard_transaction(self):
        seq = (SRC / "seq.c").read_text()
        start = seq.index("ric_dry_key_edges +=")
        end = seq.index("ric_pitch_history_begin", start)
        block = seq[start:end]
        self.assertLess(block.index("keyboard_block();"),
                        block.index("ric_rings_event_transaction_validate("))
        self.assertIn("ric_dry_events +=", block)
        self.assertIn("ric_dry_invalid", block)
        self.assertIn("ric_rings_event_transaction_fail_closed", block)

    def test_dac_probe_is_guarded_and_stereo(self):
        audio = (SRC / "audio.c").read_text()
        start = audio.index("mix_block(out, n);")
        end = audio.index("ric_audio_q15_overlay_pack", start)
        block = audio[start:end]
        self.assertIn("#if FELUCCA_RIC_PANEL_DRY_DIAG", block)
        self.assertIn("if (ric_dry_panel_diag)", block)
        self.assertIn("if (ric_dry_dac_probe)", block)
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn("ric_dry_dac_probe = (fm1_in.buttons & (1u << panel.btn[B_PLAY])) != 0u;", ui)
        self.assertIn("out[2u * i] = out[2u * i + 1u] = sample;", block)
        self.assertIn("512 : -512", block)
        self.assertLess(block.index("= sample;"), block.index("1 << OUT_SHIFT"))

    def test_audio_entry_telemetry(self):
        audio = (SRC / "audio.c").read_text()
        callback = audio[audio.index("static void audio_block("):audio.index("/* Overload")]
        self.assertLess(callback.index("++ric_dry_audio_entries;"), callback.index("if (!out)"))
        irq = audio[audio.index("void fm1_alnk0_irq(void)"):audio.index("extern void isr_alnk0")]
        self.assertLess(irq.index("++ric_dry_irq_entries;"), irq.index("if (p & FM1_AUDIO_HALF)"))
        self.assertIn("ric_dry_pending_seen |= p;", irq)
        self.assertLess(irq.index("if (p & FM1_AUDIO_HALF)"), irq.index("++ric_dry_half_entries;"))
        self.assertLess(irq.index("++ric_dry_half_entries;"), irq.index("audio_block("))
        init = audio[audio.index("static void audio_init(void)"):]
        self.assertLess(init.index("ric_dry_audio_init_stage = 1u;"), init.index("fm1_audio_init("))
        self.assertLess(init.rindex("fm1_audio_init("), init.index("ric_dry_audio_init_stage = 2u;"))
        ui = (SRC / "ric_ui.c").read_text()
        for name in ("ric_dry_profile_blocks",
                     "ric_dry_half_entries", "ric_dry_audio_entries"):
            self.assertIn(name, ui)

    def test_independent_dma_snapshot(self):
        audio = (SRC / "audio.c").read_text()
        start = audio.index("static void ric_dry_sample_audio_entry(void)")
        end = audio.index("static void audio_init(void)", start)
        block = audio[start:end]
        self.assertIn("#if FELUCCA_RIC_PANEL_DRY_DIAG", audio[:start].split("extern void isr_alnk0(void);")[-1])
        self.assertIn("fm1_audio_diag_sample(buf, HALF_WORDS, isr_alnk0", block)
        for name in ("ric_dry_dma_cfg", "ric_dry_raw_pending", "ric_dry_dma_halves", "ric_dry_irq_pending"):
            self.assertIn("&" + name, block)
        self.assertNotRegex(block, r"FM1_(?:ALNK|VEC|ICFG|IPND)")
        block = (SRC.parent / "hal" / "fm1_audio_diag.h").read_text()
        for register in ("FM1_ALNK_CON0", "FM1_ALNK_LEN", "FM1_ALNK_ADR3",
                         "FM1_VEC[FM1_IRQ_ALNK0]", "FM1_ICFG(FM1_IRQ_ALNK0)",
                         "fm1_icfg()", "FM1_IPND(", "fm1_audio_pending()"):
            self.assertIn(register, block)
        for bit in (1, 2, 4, 8, 16, 32):
            self.assertIn(f"cfg |= {bit}u", block)
        self.assertIn("*raw_pending |= fm1_audio_pending() & 0xF0u", block)
        self.assertIn("*dma_halves |=", block)
        self.assertIn("*irq_pending |=", block)
        self.assertNotRegex(block, r"FM1_[A-Z0-9_]+\s*(?:[|&^+\-]?=)(?!=)")
        for forbidden in ("fm1_audio_ack", "fm1_irq_on(", "fm1_irq_off(",
                          "fm1_irq_mask(", "fm1_irq_attach(", "audio_block("):
            self.assertNotIn(forbidden, block)
        main = (SRC / "main.c").read_text()
        self.assertIn("#if FELUCCA_RIC_PANEL_DRY_DIAG\n        ric_dry_sample_audio_entry();\n#endif", main)
        ui = (SRC / "ric_ui.c").read_text()
        for label, name in zip(("CFG", "RAW", "DMA", "IPND"),
                ("ric_dry_dma_cfg", "ric_dry_raw_pending", "ric_dry_dma_halves", "ric_dry_irq_pending")):
            self.assertIn(f'"{label}"', ui)
            self.assertIn(name, ui)

    def test_polled_audio_exclusive_and_bounded(self):
        audio = (SRC / "audio.c").read_text()
        irq = audio[audio.index("void fm1_alnk0_irq(void)"):audio.index("extern void isr_alnk0")]
        exclusive = irq[:irq.index("#else")]
        self.assertIn("fm1_irq_mask(FM1_IRQ_ALNK0);", exclusive)
        self.assertIn("return;", exclusive)
        self.assertNotIn("audio_block(", exclusive)
        poll = audio[audio.index("static void ric_audio_poll_diag(void)"):audio.index("static void audio_init(void)")]
        self.assertLess(poll.index("fm1_audio_pending()"), poll.index("if (!(p & FM1_AUDIO_HALF)) return;"))
        self.assertLess(poll.index("ric_audio_poll_accept(&last, half)"), poll.index("audio_block("))
        self.assertLess(poll.index("fm1_audio_ack_half()"), poll.index("audio_block("))
        self.assertNotIn("fm1_alnk0_irq(", poll)
        self.assertNotIn("++ric_dry_irq_entries", poll)
        self.assertIn("ric_dry_poll_late", poll)
        self.assertIn("audio_block(&ric_dry_poll_stage[b], CTL)", poll)
        self.assertNotIn("audio_block(&abuf", poll)
        self.assertLess(poll.index("volatile int32_t *dst = abuf"),
                        poll.index("audio_block(&ric_dry_poll_stage"))
        self.assertLess(poll.index("dst[w] = publish ? ric_dry_poll_stage"),
                        poll.index("fm1_audio_ack_half()"))
        self.assertIn("ric_dry_poll_half_peak", poll)
        self.assertIn("ric_dry_poll_gap_peak", poll)
        init = audio[audio.index("static void audio_init(void)"):]
        self.assertLess(init.rindex("fm1_audio_init("), init.index("fm1_irq_mask(FM1_IRQ_ALNK0)"))
        main = (SRC / "main.c").read_text()
        self.assertEqual(main.count("ric_audio_poll_diag();"), 1)
        self.assertIn("ric_audio_poll_phase(RIC_POLL_MAIN);", main)
        self.assertLess(main.index("ui_draw();"), main.index("ric_audio_poll_phase(RIC_POLL_IDLE);"))
        self.assertIn("uint32_t draw_ticks = fm1_ticks() - draw_start;", main)
        self.assertLess(main.index("audio_init();"), main.index("fm1_irq_enable_all();", main.index("audio_init();")))
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn('"POLL AUDIO "', ui)
        self.assertIn('"LATE"', ui)
        self.assertIn("ric_dry_poll_late", ui)

    def test_dma_overrun_preserves_pending_half(self):
        audio = (SRC / "audio.c").read_text()
        poll = audio[audio.index("static void ric_audio_poll_diag(void)"):audio.index("static void audio_init(void)")]
        self.assertEqual(poll.count("fm1_audio_ack_half();"), 1)
        self.assertIn("goto late;", poll)
        self.assertNotIn("fm1_audio_ack_half", poll[poll.index("late:"):])
        for name in ("ric_dry_poll_half_peak", "ric_dry_poll_gap_peak", "ric_dry_poll_published"):
            self.assertIn(name, (SRC / "ric_ui.c").read_text())

    def test_executable_dma_staging_and_deadlines(self):
        import subprocess
        import tempfile
        audio = (SRC / "audio.c").read_text()
        start = audio.index("#define RIC_POLL_HALF_TICKS")
        end = audio.index("\n#endif\n\nstatic void audio_init", start)
        # Compile the exact production service with a deterministic DMA/timer
        # model, not a separate reimplementation. Distinct sentinel halves
        # catch accidental writes to active DMA or discarded staging.
        prelude = r"""
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include "ric_audio_poll_gate.h"
#include "ric_dma_signal_diag.h"
#define FELUCCA_RIC_PERF_EXCITE 1
static ric_dma_signal_diag_t ric_dry_dma_signal;
static uint32_t ric_dry_render_signal_peak;
#ifndef HALF_FRAMES
#define HALF_FRAMES 128u
#endif
#define BLOCKS (HALF_FRAMES / CTL)
#define CTL 32u
#define HALF_WORDS (HALF_FRAMES * 2u)
#define DAC_TICKS 544u
#define FM1_TICKS_PER_US 24u
#define FM1_AUDIO_HALF 128u
#define FELUCCA_RIC_PANEL_POLL_DIAG 1
static uint32_t scans;
static void panel_poll_diag_scan(void) { ++scans; }
#define PERIOD (HALF_FRAMES * DAC_TICKS)
typedef struct { int32_t mix_words[2u * CTL]; } ric_audio_q15_overlay_t;
static struct { ric_audio_q15_overlay_t blocks[2u * HALF_FRAMES / CTL]; } abuf;
static uint32_t now, cost, renders, acks, ric_dry_half_entries, ric_dry_pending_seen;
static struct { uint32_t stage; } felucca_dbg = {9u};
static uint8_t pending;
static uint32_t reads, jump_on_read;
static uint32_t fm1_ticks(void) { return now; }
static uint32_t fm1_audio_free_half(void) {
    if (++reads == jump_on_read) now += PERIOD;
    return (now / PERIOD) & 1u;
}
static uint8_t fm1_audio_pending(void) { return pending; }
static void fm1_audio_ack_aux(uint8_t p) { (void)p; }
static void fm1_audio_ack_half(void) { assert(felucca_dbg.stage == 29u); ++acks; pending = 0; }
static void audio_block(ric_audio_q15_overlay_t *o, uint32_t n) {
    assert(n == CTL);
    assert(felucca_dbg.stage == (HALF_FRAMES == 128u ? 20u : 60u) + renders % BLOCKS);
    for (uint32_t i = 0; i < 2u * CTL; ++i) o->mix_words[i] = 1000 + (int32_t)renders;
    ric_dry_render_signal_peak = 1000u + renders;
    ++renders; now += cost;
}
static void expect_half(uint32_t half, int32_t value) {
    for (uint32_t b = 0; b < HALF_FRAMES / CTL; ++b)
        for (uint32_t w = 0; w < 2u * CTL; ++w)
            assert(abuf.blocks[half * (HALF_FRAMES / CTL) + b].mix_words[w] == value);
}
"""
        checks = r"""
int main(void) {
    assert(ric_c_float_runtime_probe());
    (void)ric_dry_ui_draw_peak;
    (void)ric_dry_scan_peak; (void)ric_dry_scan_late;
    now = 20; pending = FM1_AUDIO_HALF; cost = 1000;
    ric_audio_poll_diag();
    assert(felucca_dbg.stage == 9u);
    assert(ric_dry_poll_late == 1 && renders == 0 && acks == 0);
    expect_half(0, 0); expect_half(1, 0);
    now = PERIOD - 50; ric_audio_poll_diag();
    now = PERIOD + 10; ric_audio_poll_diag();
    assert(renders == 1u * BLOCKS && acks == 1 && ric_dry_poll_published == 0);
    assert(ric_dry_poll_prime == 1 && scans == 3u + BLOCKS);
    assert(ric_dry_dma_signal.rendered == 1 && !ric_dry_dma_signal.published &&
           !ric_dry_dma_signal.discarded && ric_dry_dma_signal.pending_peak == 999u + BLOCKS);
    expect_half(0, 0); expect_half(1, 0);
    now = 2 * PERIOD - 50; ric_audio_poll_diag();
    now = 2 * PERIOD + 10; pending = FM1_AUDIO_HALF;
    cost = PERIOD / BLOCKS + 100; ric_audio_poll_diag();
    assert(renders == 2u * BLOCKS && acks == 2 && ric_dry_poll_published == 1);
    assert(ric_dry_poll_half_peak == PERIOD + 100u * BLOCKS);
    expect_half(1, 0);
    for (uint32_t b = 0; b < BLOCKS; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[b].mix_words[w] == 1000 + (int32_t)b);
    // A slightly late render can still publish within the following half.
    pending = FM1_AUDIO_HALF; cost = 1000; ric_audio_poll_diag();
    assert(renders == 3u * BLOCKS && acks == 3 && ric_dry_poll_published == 2);
    for (uint32_t b = 0; b < BLOCKS; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[BLOCKS + b].mix_words[w] == 1000 + (int32_t)BLOCKS + (int32_t)b);

    // Two periods elapsed without a poll: sticky pending is not freshness.
    now = 6 * PERIOD + 20; pending = FM1_AUDIO_HALF; ric_audio_poll_diag();
    assert(renders == 3u * BLOCKS && acks == 3 && ric_dry_poll_late == 2);
    now = 7 * PERIOD - 50; ric_audio_poll_diag();
    now = 7 * PERIOD + 10; ric_audio_poll_diag();
    assert(renders == 4u * BLOCKS && acks == 4 && ric_dry_poll_prime == 2);
    expect_half(1, 0); // recovery primes silence, not stale audio
    // Preemption after first bounded copy: no ACK, no further writes/render.
    now = 8 * PERIOD - 50; ric_audio_poll_diag();
    now = 8 * PERIOD + 10; pending = FM1_AUDIO_HALF;
    jump_on_read = reads + 4;
    ric_audio_poll_diag();
    assert(felucca_dbg.stage == 9u && renders == 4u * BLOCKS && acks == 4);
    assert(ric_dry_poll_published == 2 && ric_dry_poll_late == 3);
    assert(ric_dry_dma_signal.rendered == 4 && ric_dry_dma_signal.published == 2 &&
           ric_dry_dma_signal.discarded == 2 && !ric_dry_dma_signal.pending_peak);
    for (uint32_t w = 0; w < 64; ++w) assert(abuf.blocks[0].mix_words[w] == 1000 + (int32_t)(3u * BLOCKS));
    for (uint32_t b = 1; b < BLOCKS; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[b].mix_words[w] == 1000 + (int32_t)b);
    // Recover from the interruption, then a render taking >2 periods is discarded.
    now = 9 * PERIOD + 50; ric_audio_poll_diag();
    now = 10 * PERIOD - 50; ric_audio_poll_diag();
    now = 10 * PERIOD + 10; cost = 2u * PERIOD / BLOCKS + 100; ric_audio_poll_diag();
    assert(renders == 5u * BLOCKS && acks == 5 && ric_dry_poll_published == 2);
    assert(ric_dry_poll_late == 5);
    assert(ric_dry_dma_signal.rendered == 5 && ric_dry_dma_signal.published == 2 &&
           ric_dry_dma_signal.discarded == 3 && !ric_dry_dma_signal.pending_peak);
    expect_half(0, 0); expect_half(1, 0);

    // Same pending after a long render, then a fresh transition observed
    // too late for the conservative copy reserve: reject without touching DMA.
    pending = FM1_AUDIO_HALF; ric_audio_poll_diag();
    now = 13 * PERIOD + 10; ric_audio_poll_diag();
    assert(renders == 5u * BLOCKS && acks == 5 && pending == FM1_AUDIO_HALF);
    assert(ric_dry_poll_late == 6);
    expect_half(0, 0); expect_half(1, 0);
    now = 14 * PERIOD - 50; ric_audio_poll_diag();
    now = 14 * PERIOD + 10; cost = 1000; ric_audio_poll_diag();
    assert(renders == 6u * BLOCKS && acks == 6 && ric_dry_poll_prime == 4);
    now = 15 * PERIOD - 50; ric_audio_poll_diag();
    now = 15 * PERIOD + 10; pending = FM1_AUDIO_HALF; ric_audio_poll_diag();
    assert(renders == 7u * BLOCKS && acks == 7 && ric_dry_poll_published == 3);
    for (uint32_t b = 0; b < BLOCKS; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[BLOCKS+b].mix_words[w] == 1000 + (int32_t)(5u * BLOCKS) + (int32_t)b);

    assert(ric_dry_dma_signal.rendered == 7 && ric_dry_dma_signal.published == 3 &&
           ric_dry_dma_signal.discarded == 3 && ric_dry_dma_signal.pending_peak);
    assert(ric_dry_dma_signal.published_peak == 999u + 6u * BLOCKS);
    // Phase boundary polls account the elapsed gap to the phase ending.
    // Check wrap, repeated observations, and that no audio is generated.
    pending = 0; ric_dry_poll_seen = 0;
    memset(ric_dry_phase_gap, 0, sizeof ric_dry_phase_gap);
    ric_dry_phase = RIC_POLL_MAIN;
    now = UINT32_MAX - 100; ric_audio_poll_phase(RIC_POLL_CANVAS);
    now += 200; ric_audio_poll_phase(RIC_POLL_SETUP);
    now += 700; ric_audio_poll_phase(RIC_POLL_WAIT);
    now += 300; ric_audio_poll_diag();
    now += 200; ric_audio_poll_phase(RIC_POLL_IDLE);
    now += 500; ric_audio_poll_phase(RIC_POLL_MAIN);
    now += 400; ric_audio_poll_diag();
    assert(ric_dry_phase_gap[RIC_POLL_MAIN] == 400);
    assert(ric_dry_phase_gap[RIC_POLL_CANVAS] == 200);
    assert(ric_dry_phase_gap[RIC_POLL_SETUP] == 700);
    assert(ric_dry_phase_gap[RIC_POLL_WAIT] == 300);
    assert(ric_dry_phase_gap[RIC_POLL_IDLE] == 500);
    return 0;
}
"""
        # Same 4096 rendered/published control blocks for each configuration.
        # Execute the real poll service against identical modeled work per CTL,
        # and verify the ordered output independently of the half size.
        benchmark = r"""
#include <stdio.h>
#include <time.h>
int main(void) {
    assert(ric_c_float_runtime_probe());
    (void)ric_dry_ui_draw_peak;
    (void)ric_dry_scan_peak; (void)ric_dry_scan_late;
    (void)ric_audio_poll_phase;
    (void)expect_half;
    uint32_t hash = 2166136261u, frames = 0;
    clock_t began = clock();
    cost = 1000;
    for (uint32_t i = 1; i <= 4096u / BLOCKS + 1u; ++i) {
        now = i * PERIOD - 50u;
        pending = 0; ric_audio_poll_diag();
        now = i * PERIOD + 10u;
        pending = FM1_AUDIO_HALF; ric_audio_poll_diag();
        if (i == 1u) continue;
        uint32_t half = i & 1u;
        for (uint32_t b = 0; b < BLOCKS; ++b) {
            const int32_t *samples = abuf.blocks[half * BLOCKS + b].mix_words;
            for (uint32_t w = 0; w < 2u * CTL; ++w) {
                assert(samples[w] == 1000 + (int32_t)((i - 2u) * BLOCKS + b));
                hash = (hash ^ (uint32_t)samples[w]) * 16777619u;
            }
            frames += CTL;
        }
    }
    assert(frames == 4096u * CTL);
    assert(ric_dry_poll_late == 0 && ric_dry_poll_prime == 1);
    assert(ric_dry_poll_published == 4096u / BLOCKS);
    assert(ric_dry_dma_signal.published == 4096u / BLOCKS &&
           ric_dry_dma_signal.rendered == 4096u / BLOCKS + 1 &&
           !ric_dry_dma_signal.discarded && ric_dry_dma_signal.pending_peak);
    printf("DMA benchmark frames=%u published=%u late=%u hash=%08x host_seconds=%.6f\n",
           frames, ric_dry_poll_published, ric_dry_poll_late, hash,
           (double)(clock() - began) / CLOCKS_PER_SEC);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "poll.c"
            exe = Path(d) / "poll"
            hashes = []
            for frames in (128, 256):
                src.write_text(prelude + audio[start:end] + checks)
                subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                f"-DHALF_FRAMES={frames}u", "-I", str(SRC), str(src),
                                "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)
                # Exact schedule simulation, not device timing. Show budget
                # and fixed overhead frequency for the two candidate sizes.
                print(f"DMA {frames}: period_us={frames * 544 / 24:.2f}, "
                      f"boundary_hz={24000000 / (frames * 544):.2f}, "
                      f"staging_bytes={frames * 8}, total_dma_and_stage={frames * 24}")
                src.write_text(prelude + audio[start:end] + benchmark)
                subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                f"-DHALF_FRAMES={frames}u", "-I", str(SRC), str(src),
                                "-o", str(exe)], check=True)
                result = subprocess.check_output([str(exe)], text=True).strip()
                print(result)
                hashes.append(result.split("hash=")[1].split()[0])
            self.assertEqual(hashes[0], hashes[1])


    def test_executable_cooperative_panel_cadence(self):
        import subprocess
        import tempfile
        main = (SRC / "main.c").read_text()
        a = main.index("static void panel_poll_diag_service(")
        b = main.index("\n#endif\n#endif\n", a) + len("\n#endif")
        timer = (SRC / "timer5.c").read_text()
        prelude = r"""
#include <stdint.h>
#include <assert.h>
#include "ric_perf_window.h"
static ric_perf_window_t ric_dry_panel_windows[2];
#define FM1_TICKS_PER_US 1u
#define FELUCCA_RIC_AUDIO_POLL_DIAG 1
#define FELUCCA_UART 1
#define FELUCCA_UAC 1
static uint32_t now, scans, acks, usb, uart, uac, fm1_ms, t5_nested_ticks;
static uint32_t ric_dry_scan_peak, ric_dry_scan_late, masked;
static struct { uint32_t timer_irqs, in_audio, nested; } felucca_dbg;
static uint32_t fm1_ticks(void) { return now; }
static void fm1_irq_off(void) { assert(!masked); masked = 1; }
static void fm1_irq_on(void) { assert(masked); masked = 0; }
static void fm1_timer5_ack(void) { assert(masked); ++acks; }
static void fm1_input_tick(void) { assert(masked); ++scans; }
static void usb_poll(void) { assert(masked); ++usb; }
static void uart_midi_poll(void) { ++uart; }
static void uac_service(void) { ++uac; }
"""
        checks = r"""
int main(void) {
    now = 100; panel_poll_diag_scan();
    assert(scans == 1 && acks == 1 && usb == 0 && timer5_usb_owed);
    now = 120; panel_poll_diag(); // flush owed USB without double scanning
    assert(scans == 1 && usb == 1 && !timer5_usb_owed && !masked);
    now = 199; panel_poll_diag_scan(); assert(scans == 1);
    now = 200; panel_poll_diag_scan(); assert(scans == 2);
    now = 300; panel_poll_diag_scan(); assert(scans == 3 && uart == 1);
    now = 1100; panel_poll_diag_scan(); // no catch-up burst
    assert(scans == 4 && ric_dry_scan_late == 1 && ric_dry_scan_peak == 800);
    assert(fm1_ms == 1 && usb == 1 && !felucca_dbg.nested);
    now = 1200; panel_poll_diag_scan();
    now = 1300; panel_poll_diag_scan();
    assert(scans == 6 && timer5_usb_owed && usb == 1);
    panel_poll_diag(); assert(scans == 6 && usb == 2 && !timer5_usb_owed);
    // The upstream IRQ path still handles nested UART/UAC and defers USB.
    for (unsigned i = 0; i < 5; ++i) {
        now += 100; felucca_dbg.in_audio = 1;
        fm1_irq_off(); fm1_timer5_irq(); fm1_irq_on();
    }
    assert(felucca_dbg.nested == 5 && uac == 1 && usb == 2 && timer5_usb_owed);
    felucca_dbg.in_audio = 0;
    panel_poll_diag(); assert(usb == 3 && !timer5_usb_owed && !masked);
    assert(ric_dry_panel_windows[1].count == 6);
    assert(ric_dry_panel_windows[0].count == 1);
    now += 100; panel_poll_diag();
    assert(ric_dry_panel_windows[0].count == 2);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "panel.c"
            exe = Path(d) / "panel"
            src.write_text(prelude + timer + main[a:b] + checks)
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(SRC), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_cooperative_lcd_wait(self):
        import subprocess
        import tempfile
        ui = (SRC / "ric_ui.c").read_text()
        lcd = (SRC / "lcd.c").read_text()
        blit = ui[ui.index("static void ric_ui_blit("):ui.index("static void ric_ui_project_draw(")]
        self.assertLess(blit.index("ric_audio_poll_phase(RIC_POLL_SETUP)"), blit.index("cv_blit(x, y)"))
        self.assertLess(blit.index("cv_blit(x, y)"), blit.index("ric_audio_poll_phase(RIC_POLL_WAIT)"))
        self.assertLess(blit.index("ric_audio_poll_phase(RIC_POLL_WAIT)"), blit.index("lcd_sync_cooperative(ric_audio_poll_diag)"))
        self.assertLess(blit.index("lcd_sync_cooperative(ric_audio_poll_diag)"), blit.index("ric_audio_poll_phase(RIC_POLL_MAIN)"))
        self.assertEqual(ui.count("ric_ui_begin(240u,"), 4)
        begin = ui[ui.index("static void ric_ui_begin("):ui.index("static void ric_ui_blit(")]
        self.assertLess(begin.index("ric_audio_poll_phase(RIC_POLL_CANVAS)"), begin.index("cv_begin(w, h, bg)"))
        self.assertEqual(ui.count("ric_ui_blit(0u,"), 4)
        self.assertIn("fm1_lcd_wait_cooperative(service);", lcd)
        self.assertIn("fm1_lcd_wait();", lcd)  # ordinary / fault / boot path remains
        program = r"""
#include <stdint.h>
#include <assert.h>
#define FM1_TICKS_PER_US 24u
static volatile uint32_t FM1_LCD_SPI_CON;
static uint32_t fm1_lcd_timeouts, now, calls, finish_at, frozen;
static uint32_t fm1_ticks(void) { if (!frozen) now += 24u; return now; }
#include "fm1_lcd_poll_diag.h"
static void service(void) {
    ++calls;
    if (calls == finish_at) FM1_LCD_SPI_CON |= 0x8000u;
}
int main(void) {
    // Already complete: no unnecessary audio service, clear as BSP does.
    FM1_LCD_SPI_CON = 0x8000u;
    fm1_lcd_wait_cooperative(service);
    assert(calls == 0 && fm1_lcd_timeouts == 0 && (FM1_LCD_SPI_CON & 0x4000u));
    // Long DMA wait with timer rollover and three cooperative calls.
    FM1_LCD_SPI_CON = 0u; now = UINT32_MAX - 1000u; finish_at = 3u;
    fm1_lcd_wait_cooperative(service);
    assert(calls == 3 && fm1_lcd_timeouts == 0 && (FM1_LCD_SPI_CON & 0x4000u));
    // Stuck transfer times out: service remains available until the cap.
    FM1_LCD_SPI_CON = 0u; calls = 0u; finish_at = 0u;
    fm1_lcd_wait_cooperative(service);
    assert(calls > 1000 && fm1_lcd_timeouts == 1 && (FM1_LCD_SPI_CON & 0x4000u));
    // Frozen timer still terminates via the original spin bound.
    FM1_LCD_SPI_CON = 0u; calls = 0u; frozen = 1u;
    fm1_lcd_wait_cooperative(service);
    assert(calls == 1 && fm1_lcd_timeouts == 2 && (FM1_LCD_SPI_CON & 0x4000u));
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "lcd.c"
            exe = Path(d) / "lcd"
            src.write_text(program)
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(SRC.parent / "hal"), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_snapshot_redraw_isolation(self):
        import subprocess
        import tempfile
        ui = (SRC / "ric_ui.c").read_text()
        # Compile the exact dirty predicate for regular and diagnostic paths.
        start = ui.index("    if (pressed ||\n#if !FELUCCA_RIC_AUDIO_POLL_DIAG")
        end = ui.index("    ric_ui_publish();", start)
        gate = ui[start:end]
        program = r"""
#include <assert.h>
#include <stdint.h>
static struct { int draw_dirty; } ric_ui;
static struct { int force; } ui;
static int redraw(uint32_t pressed, uint32_t notes, int select_delta,
                  int algo_delta, int preset_delta, int k) {
    int knobs[4] = {k, 0, 0, 0};
    ric_ui.draw_dirty = ui.force = 0;
    (void)notes;
""" + gate + r"""
    assert(ric_ui.draw_dirty == ui.force);
    return ui.force;
}
int main(void) {
    assert(!redraw(0,0,0,0,0,0));
    assert(redraw(0,1,0,0,0,0) == !FELUCCA_RIC_AUDIO_POLL_DIAG);
    assert(redraw(1,0,0,0,0,0));
    assert(redraw(0,0,1,0,0,0));
    assert(redraw(0,0,0,1,0,0));
    assert(redraw(0,0,0,0,1,0));
    assert(redraw(0,0,0,0,0,1));
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "snapshot.c"
            exe = Path(d) / "snapshot"
            src.write_text(program)
            for flag in ("0", "1"):
                subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                "-DFELUCCA_RIC_AUDIO_POLL_DIAG=" + flag,
                                str(src), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)
        self.assertIn("#if !FELUCCA_RIC_AUDIO_POLL_DIAG\n    if (ric_ui.page == RIC_UI_PERFORMANCE && panel_second != last_panel_second)", ui)
        self.assertIn("#if !FELUCCA_RIC_AUDIO_POLL_DIAG\n    if (ric_ui.page == RIC_UI_PERFORMANCE && last_master != song.master_q12)", ui)
        self.assertIn("case B_HOME: ric_ui_set_page(RIC_UI_PERFORMANCE);", ui)
        self.assertIn("case B_GLO: ric_ui_set_page(RIC_UI_GLOBAL);", ui)
        for name in ("MAINus", "CANVus", "SETus", "SPIus", "LOOPus"):
            self.assertIn(f'"{name}"', ui)
        self.assertIn("ric_dry_phase_gap[j] / FM1_TICKS_PER_US", ui)

    def test_reset_breadcrumb_display(self):
        ui = (SRC / "ric_ui.c").read_text()
        main = (SRC / "main.c").read_text()
        for name in ("BOOT", "RST", "STG", "FAULT", "PC", "DRAWus"):
            self.assertIn(f'"{name}"', ui)
        for name in ("felucca_dbg.boots", "felucca_dbg.prev_rst", "felucca_dbg.prev_stage",
                     "fm1_crash.magic == FM1_CRASH_MAGIC", "fm1_crash.pc", "ric_dry_ui_draw_peak"):
            self.assertIn(name, ui)
        self.assertIn("felucca_dbg.prev_stage = felucca_dbg.stage", main)
        self.assertIn("felucca_dbg.prev_rst = fm1_boot.p3_rst", main)

    def test_dry_clouds_bypass_display(self):
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn('#if FELUCCA_RIC_PANEL_DRY_DIAG\n        cv_text(10, 78, &AF_S, "DRY: BYPASS", ink);', ui)

    def test_consumer_profiling(self):
        fx = (SRC / "fx.c").read_text()
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn("uint32_t dsp_start = fm1_ticks();", fx)
        self.assertIn("uint32_t dsp_ticks = fm1_ticks() - dsp_start;", fx)
        for name in ("ric_dry_dsp_idle_ticks", "ric_dry_dsp_active_ticks"):
            self.assertIn(name, fx)
            self.assertIn(name + " / FM1_TICKS_PER_US", ui)

    def test_profiling_build_flag_and_overrange(self):
        build = (SRC.parent.parent / "tools" / "check_upstream_dsp_compile.py").read_text()
        self.assertIn('bridge_flags = ["-DFELUCCA_RIC_PANEL_DRY_DIAG=1"]', build)
        self.assertIn('invoke([*link_common, *bridge_flags,', build)
        fx = (SRC / "fx.c").read_text()
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn("ric_dry_overrange_samples += (l > 32767 || l < -32768);", fx)
        self.assertIn("ric_dry_overrange_samples += (r > 32767 || r < -32768);", fx)
        self.assertIn('"OVR"', ui)
        self.assertIn("ric_dry_overrange_samples};", ui)

    def test_executable_stage_accumulation(self):
        import subprocess
        import tempfile
        fx = (SRC / "fx.c").read_text()
        start = fx.index("#ifndef FELUCCA_RIC_PERF_PROFILE_OFF")
        end = fx.index("\n}", fx.index("void ric_dry_stage_end", start)) + 2
        hooks = fx[start:end]
        reset = fx[fx.index("        for (uint32_t stage = 0; stage < 5u; ++stage) ric_dry_stage_total"):fx.index("        uint32_t dsp_start = fm1_ticks();")]
        publish = fx[fx.index("        if (ric_dry_stage_total[0]"):fx.index("        if (dsp_result == 0 && frames == n)")]
        program = "#include <stdint.h>\n#include <assert.h>\nstatic uint32_t now;\nstatic uint32_t fm1_ticks(void) { return now; }\n" + hooks + "\nint main(void) {\n" + reset + """
        now = 0xfffffff0u;
        ric_dry_stage_begin(2); now += 24; ric_dry_stage_end(2);
        ric_dry_stage_begin(2); now += 48; ric_dry_stage_end(2);
        ric_dry_stage_begin(0); now += 12; ric_dry_stage_end(0);
        ric_dry_stage_begin(4); now += 31; ric_dry_stage_end(4);
        """ + publish + """
        assert(ric_dry_stage_peak[2] == 72 && ric_dry_stage_peak[0] == 12);
        assert(ric_dry_profile_blocks == 1);
        assert(ric_dry_stage_peak[4] == 31);
        """ + reset + publish + """
        assert(ric_dry_stage_peak[2] == 72 && ric_dry_profile_blocks == 1);
        ric_dry_profile_enabled = 0;
        ric_dry_stage_begin(2); now += 100; ric_dry_stage_end(2);
        assert(ric_dry_stage_total[2] == 0 && ric_dry_stage_peak[2] == 72);
        return 0;
        }
        """
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "profile.c"
            exe = Path(d) / "profile"
            src.write_text(program)
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_executable_perf_window_and_dac_baseline(self):
        import subprocess
        import tempfile
        program = r"""
#include <assert.h>
#include "ric_perf_window.h"
int main(void) {
    ric_perf_window_t w = {0};
    ric_perf_record(&w, 10, 15);
    ric_perf_record(&w, 20, 40);
    ric_perf_record(&w, 41, 40);
    assert(w.count == 2 && w.dsp_sum == 30 && w.block_sum == 55);
    assert(w.block_peak == 40 && w.outliers == 1);
    for (unsigned i = 2; i < 1024; ++i) ric_perf_record(&w, 0, RIC_PERF_MAX_TICKS);
    assert(w.count == 1024 && w.block_peak == RIC_PERF_MAX_TICKS);
    uint32_t sum = w.block_sum;
    ric_perf_record(&w, 0, 1);
    assert(w.count == 1024 && w.block_sum == sum);
    return 0;
}
"""
        audio = (SRC / "audio.c").read_text()
        probe = audio[audio.index("#if FELUCCA_RIC_PERF_DAC_ONLY\n    /* Separate"):audio.index("ric_audio_block_start_ticks = RIC_AUDIO_BLOCK_START_TICKS();")]
        self.assertNotIn("mix_block(", probe)
        self.assertIn("return;", probe)
        self.assertIn("const uint8_t active = !!ric_dry_dac_probe;", probe)
        self.assertIn("active ?", probe)
        self.assertIn("ric_perf_record(&ric_dry_perf_windows[ric_dry_profile_enabled][active]", probe)
        self.assertIn("0u, fm1_ticks() - started", probe)
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "perf.c"
            exe = Path(d) / "perf"
            src.write_text(program)
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(SRC), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_c_fpu_profile_and_ir_backend(self):
        import ast
        build = (SRC.parents[1] / "tools" / "build.py").read_text()
        tree = ast.parse(build)
        node = next(n for n in tree.body if isinstance(n, ast.FunctionDef)
                    and n.name == "ric_app_float_flags")
        ns = {}
        exec(compile(ast.Module(body=[node], type_ignores=[]), "<flags>", "exec"), ns)
        select = ns["ric_app_float_flags"]
        self.assertEqual(select({}), [])
        self.assertEqual(select({"FELUCCA_RIC_C_FPU": "0"}), [])
        with self.assertRaises(SystemExit):
            select({"FELUCCA_RIC_C_FPU": "2"})
        flags = {"FELUCCA_RIC_C_FPU": "1"}
        with self.assertRaises(SystemExit):
            select(flags)
        for key in ("FELUCCA_RIC", "FELUCCA_RIC_RUNTIME", "FELUCCA_RIC_PANEL_DIAG",
                    "FELUCCA_RIC_PANEL_POLL_DIAG", "FELUCCA_RIC_PANEL_DRY_DIAG",
                    "FELUCCA_RIC_AUDIO_POLL_DIAG", "FELUCCA_RIC_CLOUDS_DIAG_BYPASS"):
            flags[key] = "1"
        self.assertEqual(select(flags), ["-mcpu=r3", "-mfprev1", "-ffp-contract=off"])
        self.assertIn("flags.extend(float_flags)", build)
        self.assertIn('f for f in flags if not f.startswith(("-I", "-D", "-W"))', build)
        self.assertLess(build.index("flags.extend(float_flags)"), build.index("cmain ="))

    def test_executable_dac_only_waveform_and_peak(self):
        import subprocess
        import tempfile
        audio = (SRC / "audio.c").read_text()
        start = audio.index("    {\n        static uint32_t phase;", audio.index(
            "#if FELUCCA_RIC_PERF_DAC_ONLY\n    /* Separate"))
        end = audio.index("\n#endif", start)
        probe = audio[start:end]
        program = r"""
#include <assert.h>
#include <stdint.h>
#include "ric_perf_window.h"
#define OUT_SHIFT 7
static uint8_t ric_dry_dac_probe, ric_dry_profile_enabled;
static uint32_t ric_dry_dac_peak;
static ric_perf_window_t ric_dry_perf_windows[2][2];
static uint32_t fm1_ticks(void) { static uint32_t t; return ++t; }
static void render(int32_t *out, uint32_t n) {
    uint32_t i;
""" + probe + r"""
}
int main(void) {
    int32_t lr[128];
    render(lr, 64);
    for (unsigned i=0; i<128; ++i) assert(lr[i]==0);
    assert(ric_dry_dac_peak==0);
    ric_dry_dac_probe=1;
    render(lr, 0);
    assert(ric_dry_dac_peak==0);
    render(lr, 31);
    for (unsigned i=0; i<62; ++i) assert(lr[i]==-65536);
    render(lr, 33);
    assert(lr[0]==-65536 && lr[1]==-65536);
    for (unsigned i=2; i<66; ++i) assert(lr[i]==65536);
    assert(ric_dry_dac_peak==65536);
    ric_dry_dac_probe=0;
    render(lr, 64);
    for (unsigned i=0; i<128; ++i) assert(lr[i]==0);
    assert(ric_dry_dac_peak==65536);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "dac.c"
            src.write_text(program)
            exe = Path(d) / "dac"
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(SRC), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_dry_conversion_rejection_is_reported(self):
        fx = (SRC / "fx.c").read_text()
        start = fx.index("int32_t peak = ric_rings_render_mix_stereo(")
        end = fx.index("mg = (int32_t)song.master_q12", start)
        branch = fx[start:end]
        self.assertIn("if (peak < 0)", branch)
        self.assertIn("++ric_dry_errors;", branch)
        self.assertIn("ric_dry_last_valid = 0u;", branch)

    def test_perf_window_boundaries(self):
        import subprocess
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "perf_boundary"
            src = Path(__file__).with_name("ric_perf_window_boundary_test.c")
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(SRC), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_lane_window_classification_and_accounting(self):
        import subprocess
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "lane_windows"
            src = Path(__file__).with_name("ric_perf_lane_window_test.c")
            subprocess.run(["cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(SRC), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
        fx = (SRC / "fx.c").read_text()
        audio = (SRC / "audio.c").read_text()
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn("ric_perf_lane_class(counts)", fx)
        self.assertIn("ric_perf_record_lane(&ric_bench_lane_windows[ric_bench_last_class]", audio)
        self.assertIn("One-shot timeline: never mix ON/OFF samples", ui)
        self.assertIn("FELUCCA_RIC_PERF_PROFILE_OFF", fx)
        self.assertIn("LANES us PROFILE OFF", ui)

    def test_executable_excitation_timeline(self):
        import subprocess
        import tempfile
        seq = (SRC / "seq.c").read_text()
        start = seq.index("        static uint32_t cursor;", seq.index("#if FELUCCA_RIC_PERF_EXCITE"))
        end = seq.index("#else", start)
        program = """#include <stdint.h>
#include <assert.h>
#define RIC_RINGS_NOTE_ON 1
#define RIC_RINGS_NOTE_OFF 2
static uint32_t base, held, ons, offs;
static void ric_rings_stage_keyboard_at(uint32_t k, uint32_t n, uint32_t offset,
    uint8_t kind, uint8_t velocity, const uint8_t *note, uint32_t count) {
    const uint32_t expected[] = {220500,441000,661500,661500};
    assert(k < 4 && offset < n && count == 1 && *note >= 48);
    if (kind == 1) {
        assert(base + offset == expected[k] && velocity == 100 && !(held & (1u << k)));
        held |= 1u << k; ++ons;
    } else {
        assert(base + offset == 882000 && velocity == 0 && (held & (1u << k)));
        held &= ~(1u << k); ++offs;
    }
}
static void tick(uint32_t n) {
""" + seq[start:end] + """
}
int main(void) {
    for (base=0; base<1200000; base+=32) tick(32);
    assert(ons==4 && offs==4 && held==0);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "timeline.c"
            exe = Path(d) / "timeline"
            src.write_text(program)
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_executable_scan_isolation(self):
        import subprocess
        import tempfile
        timer = (SRC / "timer5.c").read_text()
        start = timer.index("#if FELUCCA_RIC_AUDIO_POLL_DIAG && FELUCCA_RIC_PERF_SCAN_OFF")
        end = timer.index("#endif", start) + len("#endif")
        program = "#include <assert.h>\nstatic unsigned scans;\nvoid fm1_input_tick(void) { ++scans; }\nint main(void) {\n" + timer[start:end] + "\nassert(scans == EXPECT); return 0; }\n"
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "scan.c"
            exe = Path(d) / "scan"
            src.write_text(program)
            for diag, off, expected in ((0, 0, 1), (1, 0, 1), (1, 1, 0)):
                subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                f"-DFELUCCA_RIC_AUDIO_POLL_DIAG={diag}",
                                f"-DFELUCCA_RIC_PERF_SCAN_OFF={off}", f"-DEXPECT={expected}",
                                str(src), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    def test_executable_lcd_isolation(self):
        import subprocess
        import tempfile
        main = (SRC / "main.c").read_text()
        start = main.index("#if FELUCCA_RIC_AUDIO_POLL_DIAG && FELUCCA_RIC_PERF_LCD_OFF")
        end = main.index("#if FELUCCA_RIC_AUDIO_POLL_DIAG\n        uint32_t draw_ticks", start)
        gate = main[start:end]
        program = "#include <assert.h>\nstatic unsigned draws;\nvoid ui_draw(void) { ++draws; }\nint main(void) {\n" + gate + "\nassert(draws == EXPECT); return 0; }\n"
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "lcd_gate.c"
            exe = Path(d) / "lcd_gate"
            src.write_text(program)
            for diag, off, expected in ((0, 0, 1), (1, 0, 1), (1, 1, 0)):
                subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                                f"-DFELUCCA_RIC_AUDIO_POLL_DIAG={diag}",
                                f"-DFELUCCA_RIC_PERF_LCD_OFF={off}", f"-DEXPECT={expected}",
                                str(src), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    def test_stage_profiling(self):
        bridge = (SRC / "rings_owner_stream_bridge.h").read_text()
        abi = (SRC.parent / "cxx" / "rings_clouds_abi.cc").read_text()
        fx = (SRC / "fx.c").read_text()
        ui = (SRC / "ric_ui.c").read_text()
        for stage in range(5):
            self.assertEqual(bridge.count(f"RIC_OWNER_PROFILE_BEGIN({stage})"), 1)
            self.assertEqual(bridge.count(f"RIC_OWNER_PROFILE_END({stage})"), 1)
        self.assertIn("#define RIC_OWNER_PROFILE_BEGIN(stage) ((void)0)", bridge)
        self.assertIn("#define RIC_OWNER_PROFILE_BEGIN(stage) ric_dry_stage_begin(stage)", abi)
        self.assertIn("fm1_ticks() - ric_dry_stage_start[stage]", fx)
        self.assertIn('{"UP", "STRUM", "PART", "DOWN", "TAIL"}', ui)
        self.assertIn("ric_dry_stage_peak[j] / FM1_TICKS_PER_US", ui)

    def test_signal_accounting_and_runtime_float_probe(self):
        import subprocess
        import tempfile
        audio = (SRC / "audio.c").read_text()
        block = audio[audio.index("        for (i = 0; i < 2u * n; ++i) {",
                                  audio.index("mix_block(out, n);")):
                      audio.index("        if (ric_dry_last_valid")]
        self.assertLess(block.index("if (!ric_dry_dac_probe)"),
                        block.index("ric_dry_render_signal_peak = magnitude"))
        self.assertIn("ric_dry_float_probe_ok = ric_c_float_runtime_probe();", audio)
        poll = audio[audio.index("static void ric_audio_poll_diag(void)"):
                     audio.index("static void ric_audio_poll_phase")]
        self.assertLess(poll.index("fm1_audio_ack_half();"),
                        poll.index("ric_dma_signal_resolve(&ric_dry_dma_signal, publish);"))
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn('"C FLOAT: PASS"', ui)
        self.assertIn('"AUD LOST"', ui)
        program = r"""
#include <assert.h>
#include "ric_dma_signal_diag.h"
int main(void) {
    ric_dma_signal_diag_t s = {0};
    assert(ric_c_float_runtime_probe());
    ric_dma_signal_rendered(&s, 0);
    ric_dma_signal_resolve(&s, 1);
    assert(s.rendered == 0 && s.published == 0 && s.discarded == 0);
    ric_dma_signal_rendered(&s, 99);
    ric_dma_signal_resolve(&s, 0);
    ric_dma_signal_resolve(&s, 1);
    assert(s.rendered == 1 && s.discarded == 1 && !s.published_peak);
    ric_dma_signal_rendered(&s, 20);
    ric_dma_signal_resolve(&s, 1);
    ric_dma_signal_rendered(&s, 10);
    ric_dma_signal_resolve(&s, 1);
    assert(s.rendered == 3 && s.published == 2 && s.published_peak == 20);
    ric_dma_signal_rendered(&s, 400);
    ric_dma_signal_rendered(&s, 5);
    assert(s.rendered == 5 && s.published == 2 && s.discarded == 2 &&
           s.pending_peak == 5 && s.published_peak == 20);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "signal.c"
            exe = Path(d) / "signal"
            src.write_text(program)
            for opt in ("-O0", "-O2", "-Os"):
                subprocess.run(["cc", "-std=c11", opt, "-Wall", "-Wextra",
                                "-Werror", "-ffp-contract=off", "-I", str(SRC),
                                str(src), "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    def test_peak_telemetry(self):
        fx = (SRC / "fx.c").read_text()
        audio = (SRC / "audio.c").read_text()
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn("if (active > ric_dry_active_peak) ric_dry_active_peak = active;", fx)
        self.assertIn("if (!ric_dry_dac_probe)", audio)
        self.assertIn("if (magnitude > ric_dry_dac_peak)", audio)
        self.assertIn("ric_dry_dac_peak >> OUT_SHIFT", ui)

if __name__ == "__main__":
    unittest.main()
