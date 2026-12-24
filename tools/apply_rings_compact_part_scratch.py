#!/usr/bin/env python3
"""Pass lane-constant Plucker controls once and compact the Part event scratch."""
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
"  // Reuse one bounded event workspace across models and lanes. Every event\n"
"  // record is eight bytes; Plucker's lane-constant controls are passed once.\n")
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
new="""          if (trigger_count &&
              scratch.plucker[trigger_count - 1].sample_offset ==
                  command.sample_offset) {
            scratch.plucker[trigger_count - 1].frequency = event_frequency;
            scratch.plucker[trigger_count - 1].reset |=
                command.reset_before_note_on ? 1u : 0u;
          } else {
            scratch.plucker[trigger_count].sample_offset =
                command.sample_offset;
            scratch.plucker[trigger_count].frequency = event_frequency;
            scratch.plucker[trigger_count].reset =
                command.reset_before_note_on ? 1u : 0u;
            ++trigger_count;
          }"""
if "scratch.plucker[trigger_count].cutoff" in s: s=once(s,old,new,"Plucker event construction")
old="""        if (!plucker_[voice].ProcessWithTriggerEvents(
                noise_burst_buffer_, size, scratch.plucker, trigger_count))"""
new="""        if (!plucker_[voice].ProcessWithTriggerEvents(
                noise_burst_buffer_, size, scratch.plucker, trigger_count,
                SemitonesToRatio((cutoff - 0.5f) * 96.0f), patch.position))"""
if new not in s: s=once(s,old,new,"Plucker event API call")
old_helper = """        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].frequency = frequency;
        events[i].cutoff = filter_cutoff * 8.0f;
        events[i].position = patch.position;
        events[i].reset = 0u;
      }
      plucker_[voice].ProcessWithTriggerEvents(
          noise_burst_buffer_, size, events, trigger_event_count);"""
new_helper = """        events[i].frequency = frequency;
        events[i].sample_offset = trigger_events[i].sample_offset;
        events[i].reset = 0u;
      }
      plucker_[voice].ProcessWithTriggerEventsFixedCutoff(
          noise_burst_buffer_, size, events, trigger_event_count,
          filter_cutoff * 8.0f, patch.position);"""
if "events[i].cutoff" in s:
    s = once(s, old_helper, new_helper, "legacy Strummer Plucker helper")
p.write_text(s)
print("Part renderer compact Plucker event integration applied.")
