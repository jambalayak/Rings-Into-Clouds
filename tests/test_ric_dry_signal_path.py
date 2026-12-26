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
        guard = "if (fm1_audio_free_half() != half)"
        self.assertEqual(poll.count(guard), 2)
        self.assertLess(poll.index(guard), poll.index("audio_block("))
        self.assertLess(poll.index("audio_block("), poll.rindex(guard))
        self.assertLess(poll.rindex(guard), poll.index("fm1_audio_ack_half()"))
        self.assertEqual(poll.count("++ric_dry_poll_late;"), 2)
        init = audio[audio.index("static void audio_init(void)"):]
        self.assertLess(init.rindex("fm1_audio_init("), init.index("fm1_irq_mask(FM1_IRQ_ALNK0)"))
        main = (SRC / "main.c").read_text()
        self.assertEqual(main.count("ric_audio_poll_diag();"), 3)
        self.assertIn("ui_draw();\n#if FELUCCA_RIC_AUDIO_POLL_DIAG\n        ric_audio_poll_diag();", main)
        self.assertLess(main.index("audio_init();"), main.index("fm1_irq_enable_all();", main.index("audio_init();")))
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn('"POLL AUDIO "', ui)
        self.assertIn('"LATE"', ui)
        self.assertIn("ric_dry_poll_late", ui)

    def test_dma_overrun_preserves_pending_half(self):
        audio = (SRC / "audio.c").read_text()
        poll = audio[audio.index("static void ric_audio_poll_diag(void)"):audio.index("static void audio_init(void)")]
        import re
        exits = re.findall(r"if \(fm1_audio_free_half\(\) != half\) \{([^}]+)\}", poll)
        self.assertEqual(len(exits), 2)
        for body in exits:
            self.assertIn("++ric_dry_poll_late;", body)
            self.assertIn("return;", body)
            self.assertNotIn("fm1_audio_ack_half", body)
        self.assertEqual(poll.count("fm1_audio_ack_half();"), 1)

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
