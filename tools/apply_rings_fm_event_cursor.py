#!/usr/bin/env python3
from pathlib import Path
import os
ROOT = Path(__file__).resolve().parents[1]
RINGS_DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
HEADER = RINGS_DSP / "fm_voice.h"
SOURCE = RINGS_DSP / "fm_voice.cc"
def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count")
    return text.replace(old, new, 1)
header = HEADER.read_text()
source = SOURCE.read_text()
if "ProcessWithTriggerEvents(" in header:
    raise SystemExit("FMVoice event cursor overlay already applied")
header = once(header, "class FMVoice {\n", """struct FMVoiceTriggerEvent { uint16_t sample_offset; };
class FMVoice {
""", "event type")
header = once(header, """  void Process(
      const float* in,
      float* out,
      float* aux,
      size_t size);
""", """  void Process(
      const float* in,
      float* out,
      float* aux,
      size_t size);
  bool ProcessWithTriggerEvents(const float* in, float* out, float* aux,
      size_t size, const FMVoiceTriggerEvent* events, size_t event_count);
""", "event API")
start = "void FMVoice::Process("
begin = source.find(start)
if begin < 0: raise SystemExit("missing FMVoice::Process")
brace = source.find("{", begin)
depth = 0
end = -1
for i in range(brace, len(source)):
    if source[i] == "{": depth += 1
    elif source[i] == "}":
        depth -= 1
        if depth == 0:
            end = i + 1
            break
if end < 0: raise SystemExit("unterminated FMVoice::Process")
method = source[begin:end]
if method.count("  while (size--) {") != 1:
    raise SystemExit("unexpected FMVoice sample loop")
method = method.replace("void FMVoice::Process(const float* in, float* out, float* aux, size_t size)", "bool FMVoice::ProcessWithTriggerEvents(const float* in, float* out, float* aux, size_t size, const FMVoiceTriggerEvent* events, size_t event_count)", 1)
method = method.replace("{", """{
  if (event_count && !events) return false;
  uint16_t previous_offset = 0;
  for (size_t i = 0; i < event_count; ++i) {
    if (events[i].sample_offset >= size ||
        (i && events[i].sample_offset <= previous_offset)) return false;
    previous_offset = events[i].sample_offset;
  }
  size_t event_index = 0;
""", 1)
method = method.replace("  while (size--) {", """  for (size_t sample = 0; sample < size; ++sample) {
    if (event_index < event_count &&
        events[event_index].sample_offset == sample) {
      TriggerInternalEnvelope();
      ++event_index;
    }""", 1)
method = method[:-1] + "  return true;\n}"
source = source[:end] + "\n\n" + method + source[end:]
HEADER.write_text(header)
SOURCE.write_text(source)
