#!/usr/bin/env python3
"""Compact the production Part event scratch while preserving per-event Plucker cutoffs."""
from pathlib import Path
import os
ROOT=Path(__file__).resolve().parents[1]
D=Path(os.environ.get("RINGS_DSP_ROOT",ROOT/"third_party/eurorack/rings/dsp"))
p=D/"part.cc"; s=p.read_text()
def once(text,old,new,label):
    if text.count(old)!=1: raise SystemExit("unexpected "+label+" anchor")
    return text.replace(old,new,1)
s=s.replace(
"  // Reuse one bounded event workspace across models and lanes. The largest\n"
"  // event representation is at most 16 bytes, keeping stack use near 1 KiB.\n",
"  // Reuse one bounded event workspace across models and lanes. Plucker events\n"
"  // are twelve bytes; the other sample-positioned event records are eight.\n")
old="""          const float event_filter_cutoff = min(
              event_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
              0.499f);
          if (trigger_count &&
              scratch.plucker[trigger_count - 1].sample_offset ==
                  command.sample_offset) {
            scratch.plucker[trigger_count - 1].frequency = event_frequency;
            scratch.plucker[trigger_count - 1].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count - 1].position = patch.position;
            scratch.plucker[trigger_count - 1].reset |=
                command.reset_before_note_on ? 1u : 0u;
          } else {
            scratch.plucker[trigger_count].sample_offset =
                command.sample_offset;
            scratch.plucker[trigger_count].frequency = event_frequency;
            scratch.plucker[trigger_count].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count].position = patch.position;
            scratch.plucker[trigger_count].reset =
                command.reset_before_note_on ? 1u : 0u;
            ++trigger_count;
          }"""
new="""          const float event_filter_cutoff = min(
              event_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
              0.499f);
          if (trigger_count &&
              scratch.plucker[trigger_count - 1].sample_offset ==
                  command.sample_offset) {
            scratch.plucker[trigger_count - 1].frequency = event_frequency;
            scratch.plucker[trigger_count - 1].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count - 1].reset |=
                command.reset_before_note_on ? 1u : 0u;
          } else {
            scratch.plucker[trigger_count].sample_offset =
                command.sample_offset;
            scratch.plucker[trigger_count].frequency = event_frequency;
            scratch.plucker[trigger_count].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count].reset =
                command.reset_before_note_on ? 1u : 0u;
            ++trigger_count;
          }"""
if "scratch.plucker[trigger_count].position" in s:s=once(s,old,new,"Plucker event construction")
old_call="""        if (!plucker_[voice].ProcessWithTriggerEvents(
                noise_burst_buffer_, size, scratch.plucker, trigger_count,
                SemitonesToRatio((cutoff - 0.5f) * 96.0f), patch.position))"""
new_call="""        if (!plucker_[voice].ProcessWithTriggerEvents(
                noise_burst_buffer_, size, scratch.plucker, trigger_count,
                patch.position))"""
if new_call not in s:s=once(s,old_call,new_call,"owner Plucker event call")
p.write_text(s)
print("Production Part uses twelve-byte Plucker events and eight-byte other event records.")
