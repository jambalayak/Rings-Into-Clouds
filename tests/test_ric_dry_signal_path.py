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
        self.assertLess(poll.index("audio_block("), poll.index("fm1_audio_ack_half()"))
        self.assertNotIn("fm1_alnk0_irq(", poll)
        self.assertNotIn("++ric_dry_irq_entries", poll)
        self.assertIn("ric_dry_poll_late", poll)
        self.assertIn("audio_block(&ric_dry_poll_stage[b], CTL)", poll)
        self.assertNotIn("audio_block(&abuf", poll)
        self.assertLess(poll.index("audio_block(&ric_dry_poll_stage"),
                        poll.index("volatile int32_t *dst = abuf"))
        self.assertLess(poll.index("dst[w] = ric_dry_poll_stage"),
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
#define HALF_FRAMES 128u
#define CTL 32u
#define HALF_WORDS (HALF_FRAMES * 2u)
#define DAC_TICKS 544u
#define FM1_TICKS_PER_US 24u
#define FM1_AUDIO_HALF 128u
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
    assert(felucca_dbg.stage == 20u + renders % 4u);
    for (uint32_t i = 0; i < 2u * CTL; ++i) o->mix_words[i] = 1000 + (int32_t)renders;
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
    (void)ric_dry_ui_draw_peak;
    // Unknown initial pending cannot publish or render.
    now = 20; pending = FM1_AUDIO_HALF; cost = 1000;
    ric_audio_poll_diag();
    assert(felucca_dbg.stage == 9u);
    assert(ric_dry_poll_late == 1 && renders == 0 && acks == 0);
    expect_half(0, 0); expect_half(1, 0);
    now = PERIOD - 50; ric_audio_poll_diag();
    assert(ric_dry_poll_late == 1 && renders == 0); // sticky pending
    now = PERIOD + 10; ric_audio_poll_diag();
    assert(renders == 4 && acks == 1 && ric_dry_poll_published == 1);
    assert(ric_dry_poll_half_peak == 4000 && ric_dry_poll_gap_peak > 0);
    expect_half(0, 0);
    for (uint32_t b = 0; b < 4; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[4 + b].mix_words[w] == 1000 + (int32_t)b);

    // Rendering crosses a boundary: full-half time is recorded but DMA
    // remains byte-identical and the next pending interrupt is not acked.
    now = 2 * PERIOD - 50; ric_audio_poll_diag();
    now = 2 * PERIOD + 10; pending = FM1_AUDIO_HALF; cost = PERIOD / 4 + 100;
    ric_audio_poll_diag();
    assert(felucca_dbg.stage == 9u);
    assert(renders == 8 && acks == 1 && pending == FM1_AUDIO_HALF);
    assert(ric_dry_poll_late == 2 && ric_dry_poll_half_peak == PERIOD + 400);
    expect_half(0, 0);
    for (uint32_t b = 0; b < 4; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[4 + b].mix_words[w] == 1000 + (int32_t)b);

    // Reacquire only from a fresh observed boundary after the overrun.
    ric_audio_poll_diag(); // unknown half after long render
    assert(ric_dry_poll_late == 3 && renders == 8 && acks == 1);
    now = 4 * PERIOD - 50; ric_audio_poll_diag();
    now = 4 * PERIOD + 10; cost = 1000; ric_audio_poll_diag();
    assert(renders == 12 && acks == 2 && ric_dry_poll_published == 2);
    for (uint32_t b = 0; b < 4; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[b].mix_words[w] == 1008 + (int32_t)b);
    // A full render may finish on the correct half but too close to the
    // boundary for the reserved publication window. Do not touch DMA.
    now = 5 * PERIOD - 50; ric_audio_poll_diag();
    now = 5 * PERIOD + 10; pending = FM1_AUDIO_HALF;
    cost = (PERIOD - 1000u) / 4u; ric_audio_poll_diag();
    assert(renders == 16 && acks == 2 && ric_dry_poll_late == 4);
    for (uint32_t b = 0; b < 4; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[4 + b].mix_words[w] == 1000 + (int32_t)b);

    // Two flips during synthesis have the same free-half bit. Time alone
    // must reject the stale result, including the ACK.
    now = 6 * PERIOD - 50; ric_audio_poll_diag();
    now = 6 * PERIOD + 10; cost = PERIOD / 2 + 100; ric_audio_poll_diag();
    assert(renders == 20 && acks == 2 && ric_dry_poll_late == 5);
    for (uint32_t b = 0; b < 4; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[b].mix_words[w] == 1008 + (int32_t)b);

    // Simulated preemption during publication: stop at the very next
    // bounded copy check, never acknowledge, never write subsequent blocks.
    // The already-copied first block cannot be rolled back safely.
    ric_audio_poll_diag();
    now = 9 * PERIOD - 50; ric_audio_poll_diag();
    now = 9 * PERIOD + 10; cost = 1000;
    jump_on_read = reads + 5;
    ric_audio_poll_diag();
    assert(felucca_dbg.stage == 9u);
    assert(renders == 24 && acks == 2 && ric_dry_poll_late == 6);
    for (uint32_t w = 0; w < 64; ++w)
        assert(abuf.blocks[4].mix_words[w] == 1020);
    for (uint32_t b = 1; b < 4; ++b)
        for (uint32_t w = 0; w < 64; ++w)
            assert(abuf.blocks[4 + b].mix_words[w] == 1000 + (int32_t)b);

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
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "poll.c"
            exe = Path(d) / "poll"
            src.write_text(prelude + audio[start:end] + checks)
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
        start = fx.index("static uint32_t ric_dry_stage_start")
        end = fx.index("\n}", fx.index("void ric_dry_stage_end", start)) + 2
        hooks = fx[start:end]
        reset = fx[fx.index("        for (uint32_t stage = 0; stage < 4u; ++stage) ric_dry_stage_total"):fx.index("        uint32_t dsp_start = fm1_ticks();")]
        publish = fx[fx.index("        if (ric_dry_stage_total[0]"):fx.index("        if (dsp_result == 0 && frames == n)")]
        program = "#include <stdint.h>\n#include <assert.h>\nstatic uint32_t now;\nstatic uint32_t fm1_ticks(void) { return now; }\n" + hooks + "\nint main(void) {\n" + reset + """
        now = 0xfffffff0u;
        ric_dry_stage_begin(2); now += 24; ric_dry_stage_end(2);
        ric_dry_stage_begin(2); now += 48; ric_dry_stage_end(2);
        ric_dry_stage_begin(0); now += 12; ric_dry_stage_end(0);
        """ + publish + """
        assert(ric_dry_stage_peak[2] == 72 && ric_dry_stage_peak[0] == 12);
        assert(ric_dry_profile_blocks == 1);
        """ + reset + publish + """
        assert(ric_dry_stage_peak[2] == 72 && ric_dry_profile_blocks == 1);
        return 0;
        }
        """
        with tempfile.TemporaryDirectory() as d:
            src = Path(d) / "profile.c"
            exe = Path(d) / "profile"
            src.write_text(program)
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_stage_profiling(self):
        bridge = (SRC / "rings_owner_stream_bridge.h").read_text()
        abi = (SRC.parent / "cxx" / "rings_clouds_abi.cc").read_text()
        fx = (SRC / "fx.c").read_text()
        ui = (SRC / "ric_ui.c").read_text()
        for stage in range(4):
            self.assertEqual(bridge.count(f"RIC_OWNER_PROFILE_BEGIN({stage})"), 1)
            self.assertEqual(bridge.count(f"RIC_OWNER_PROFILE_END({stage})"), 1)
        self.assertIn("#define RIC_OWNER_PROFILE_BEGIN(stage) ((void)0)", bridge)
        self.assertIn("#define RIC_OWNER_PROFILE_BEGIN(stage) ric_dry_stage_begin(stage)", abi)
        self.assertIn("fm1_ticks() - ric_dry_stage_start[stage]", fx)
        self.assertIn('{"UP", "STRUM", "PART", "DOWN"}', ui)
        self.assertIn("ric_dry_stage_peak[j] / FM1_TICKS_PER_US", ui)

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
