#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Source-contract checks for retired sound IDs in the opt-in RIC runtime."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
def read(path):
    return (ROOT / path).read_text()
core = read("firmware/src/core.h")
generator = read("tools/gen_samples.py")
engines = read("firmware/src/engines.c")
project = read("firmware/src/project.c")
upreset = read("firmware/src/upreset.c")
ui = read("firmware/src/ui.c")
ui_input = read("firmware/src/ui_input.c")
editor = read("firmware/src/editor.c")
settings = read("firmware/src/settings_persist.c")
voice = read("firmware/src/voice.c")
ptest = read("tests/project_test.c")
assert "#define ENGI_DIGITAL 1u" in core and "#define ENGI_FM6 12u" in core
assert "return engine == ENGI_DIGITAL || engine == ENGI_SAMPLE ||" in core
assert "engine == ENGI_GRAIN || engine == ENGI_FM6;" in core
assert "#if FELUCCA_RIC_RUNTIME\n#define NENG_SHOWN (9u + FELUCCA_SLICE + FELUCCA_ADPCM)\n#else\n#define NENG_SHOWN (12u + FELUCCA_FM4 + FELUCCA_SLICE + FELUCCA_ADPCM)\n#endif" in core
assert 'L.append("#if !FELUCCA_RIC_RUNTIME")' in generator
assert 'L.append("#endif /* !FELUCCA_RIC_RUNTIME */")' in generator
order = engines.split("static const uint8_t ENGINE_ORDER", 1)[1].split("};", 1)[0]
assert "#if !FELUCCA_RIC_RUNTIME" in order
assert "2, 3, 5, 6, 7, 9" in order
assert "2, 3, 4, 5, 6, 7, 8, 9" in order
assert "#if FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in order
assert "project_engine_is_retired(e)" in engines
claim = engines.split("static void eng_mem_claim(", 1)[1].split("\n}", 1)[0]
assert "project_engine_is_retired(t->engine)" in claim
assert "#if !FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in project
assert "#if !FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in upreset
assert "#if !FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in ui
assert "#if !FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in ui_input
assert "#if !FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in editor
assert "up_engine(k) < NENGINES" in upreset
assert "project_engine_is_retired(TSEL->eng_req)" in ui
assert "#if defined(FM4_NPRESETS) && !FELUCCA_FM4 && !FELUCCA_RIC_RUNTIME" in settings
assert "#elif FELUCCA_RIC_RUNTIME" in ptest
assert "RIC project load preserves retired IDs 1, 4, 8 and 12" in ptest
note_on = voice.split("static void trk_note_on(", 1)[1].split("\n}", 1)[0]
assert "project_engine_is_retired(t->engine)" in note_on
render = voice.split("static uint32_t track_render(", 1)[1].split("\n}", 1)[0]
assert "project_engine_is_retired(t->engine)" in render and "t->v[i].active = 0;" in render
victim = voice.split("static uint32_t voice_victim(", 1)[1].split("\n}", 1)[0]
assert "project_engine_is_retired(t->engine)" in victim
busy = voice.split("static uint32_t voices_busy(", 1)[1].split("\n}", 1)[0]
assert "project_engine_is_retired(t->engine)" in busy
print("PASS: RIC reserves IDs 1, 4, 8 and 12, preserves stored identity, hides them, and prevents sound/voice/memory use.")
