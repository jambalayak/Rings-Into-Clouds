// SPDX-License-Identifier: GPL-3.0-only
// Host-only tests for the isolated scheduler; no audio-path integration.
#include <cstdio>
#include <cstdlib>
#include <limits>
#include "firmware/src/rings_voice_event_scheduler.h"

namespace {
using namespace ric::rings_event;

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void TestNoEventAndSingleEvent() {
  State state;
  Require(Init(&state, 2), "init polyphony 2");
  Event event = {0, 1, 60.0f, 64.0f};
  Transition transition = {};
  Require(ProcessBlock(&state, 62.0f, NULL, 0, 32, NULL),
          "no-event block rejected");
  Require(state.active_voice == 0 && state.notes[0] == 62.0f,
          "no-event current note not assigned to active voice");
  Require(ProcessBlock(&state, 65.0f, &event, 1, 32, &transition),
          "single event rejected");
  Require(state.notes[0] == 60.0f, "stable note not left on previous voice");
  Require(state.active_voice == 1 && state.notes[1] == 64.0f,
          "current note not assigned to next voice");
  Require(transition.previous_voice == 0 && transition.active_voice == 1 &&
          transition.sample_offset == 0 && transition.source_mask == 1,
          "single event transition metadata incorrect");
}

void TestOrderedEventsAndPolyphony() {
  const uint8_t polyphonies[] = {1, 2, 4};
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    State state;
    Require(Init(&state, polyphonies[p]), "init supported polyphony");
    Event events[2] = {
      {3, 1, 50.0f, 51.0f},
      {11, 2, 52.0f, 53.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 49.0f, events, 2, 32, transitions),
            "two ordered events rejected");
    const uint8_t first = 0;
    const uint8_t second = polyphonies[p] == 1 ? 0 : 1;
    const uint8_t third = polyphonies[p] == 1 ? 0 :
        static_cast<uint8_t>(2 % polyphonies[p]);
    Require(transitions[0].previous_voice == first &&
            transitions[0].active_voice == second &&
            transitions[1].previous_voice == second &&
            transitions[1].active_voice == third,
            "voice rotation incorrect");
    Require(transitions[0].sample_offset == 3 &&
            transitions[1].sample_offset == 11,
            "event order/offset changed");
    if (polyphonies[p] == 4) {
      Require(state.notes[0] == 50.0f && state.notes[1] == 52.0f &&
              state.notes[2] == 53.0f,
              "four-voice stable/current note assignment incorrect");
    } else if (polyphonies[p] == 2) {
      Require(state.notes[0] == 53.0f && state.notes[1] == 52.0f,
              "two-voice stable/current note assignment incorrect");
    } else {
      Require(state.notes[0] == 53.0f,
              "one-voice retrigger note assignment incorrect");
    }
  }
}

void TestInputOwnershipChangesOnEventSample() {
  // The old voice owns input through offset-1; the new voice owns it starting
  // exactly at offset. This is a routing timeline only, not DSP integration.
  const uint8_t polyphonies[] = {2, 4};
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    State state;
    Require(Init(&state, polyphonies[p]), "init input-owner polyphony");
    Event events[2] = {
      {5, 1, 48.0f, 52.0f},
      {13, 2, 52.0f, 55.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 48.0f, events, 2, 24, transitions),
            "input-owner events rejected");
    const uint8_t initial = 0;
    const uint8_t first_owner = transitions[0].active_voice;
    const uint8_t second_owner = transitions[1].active_voice;
    uint8_t owner = 99;
    Require(InputOwnerAtSample(polyphonies[p], initial, transitions, 2, 24, 4, &owner) &&
            owner == initial, "old voice lost input before first event");
    Require(InputOwnerAtSample(polyphonies[p], initial, transitions, 2, 24, 5, &owner) &&
            owner == first_owner, "first event did not switch input at exact sample");
    Require(InputOwnerAtSample(polyphonies[p], initial, transitions, 2, 24, 12, &owner) &&
            owner == first_owner, "first voice lost input before second event");
    Require(InputOwnerAtSample(polyphonies[p], initial, transitions, 2, 24, 13, &owner) &&
            owner == second_owner, "second event did not switch input at exact sample");
  }
  uint8_t owner = 77;
  Transition invalid = {24, 1, 0, 1};
  Require(!InputOwnerAtSample(2, 0, &invalid, 1, 24, 23, &owner),
          "out-of-range ownership transition accepted");
  Require(owner == 77, "invalid ownership request modified output");
  Require(!InputOwnerAtSample(2, 2, NULL, 0, 24, 0, &owner),
          "initial owner outside selected polyphony accepted");
}

void TestMaterialisedVoiceSpans() {
  const uint8_t polyphonies[] = {1, 2, 4};
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    const uint8_t polyphony = polyphonies[p];
    State state;
    Require(Init(&state, polyphony), "init materialised timeline");
    Event events[2] = {
      {3, 1, 50.0f, 51.0f},
      {11, 2, 52.0f, 53.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 49.0f, events, 2, 24, transitions),
            "materialised timeline events rejected");

    VoiceSpan spans[kMaxEventsPerBlock + 1u] = {};
    size_t span_count = 99;
    Require(BuildVoiceSpans(polyphony, 0, transitions, 2, 24,
                            spans, kMaxEventsPerBlock + 1u, &span_count),
            "valid voice spans rejected");
    Require(span_count == 3, "event boundaries were coalesced or lost");
    const uint8_t expected[] = {
      0, static_cast<uint8_t>(polyphony == 1 ? 0 : 1),
      static_cast<uint8_t>(polyphony == 1 ? 0 : (polyphony == 2 ? 0 : 2))
    };
    const size_t starts[] = {0, 3, 11};
    const size_t ends[] = {3, 11, 24};
    for (size_t i = 0; i < span_count; ++i) {
      Require(spans[i].begin_sample == starts[i] &&
              spans[i].end_sample == ends[i] &&
              spans[i].voice == expected[i],
              "voice span boundary or owner incorrect");
    }

    // Exhaustively compare every sample against the independent cursor query.
    for (size_t sample = 0; sample < 24; ++sample) {
      uint8_t expected_owner = 99;
      uint8_t span_owner = 99;
      Require(InputOwnerAtSample(polyphony, 0, transitions, 2, 24,
                                 sample, &expected_owner),
              "reference owner query rejected valid sample");
      bool found = false;
      for (size_t i = 0; i < span_count; ++i) {
        if (sample >= spans[i].begin_sample &&
            sample < spans[i].end_sample) {
          span_owner = spans[i].voice;
          found = true;
          break;
        }
      }
      Require(found && span_owner == expected_owner,
              "materialised span owner differs at a sample");
    }
  }

  // Offset-zero and final-sample transitions must not create empty spans.
  State state;
  Require(Init(&state, 2), "init boundary timeline");
  Event events[2] = {
    {0, 1, 60.0f, 61.0f},
    {23, 2, 62.0f, 63.0f}
  };
  Transition transitions[2] = {};
  Require(ProcessBlock(&state, 64.0f, events, 2, 24, transitions),
          "boundary timeline events rejected");
  VoiceSpan spans[kMaxEventsPerBlock + 1u] = {};
  size_t span_count = 0;
  Require(BuildVoiceSpans(2, 0, transitions, 2, 24, spans,
                          kMaxEventsPerBlock + 1u, &span_count),
          "boundary voice spans rejected");
  Require(span_count == 2 && spans[0].begin_sample == 0 &&
          spans[0].end_sample == 23 && spans[0].voice == 1 &&
          spans[1].begin_sample == 23 && spans[1].end_sample == 24 &&
          spans[1].voice == 0,
          "boundary events produced incorrect non-empty spans");

  // A one-voice retrigger retains its event boundary despite unchanged owner.
  Require(Init(&state, 1), "init single-voice timeline");
  Event retriggers[2] = {
    {4, 1, 60.0f, 61.0f},
    {9, 2, 61.0f, 62.0f}
  };
  Require(ProcessBlock(&state, 62.0f, retriggers, 2, 12, transitions),
          "single-voice retriggers rejected");
  Require(BuildVoiceSpans(1, 0, transitions, 2, 12, spans,
                          kMaxEventsPerBlock + 1u, &span_count) &&
          span_count == 3 && spans[0].end_sample == 4 &&
          spans[1].begin_sample == 4 && spans[1].end_sample == 9 &&
          spans[2].begin_sample == 9 && spans[2].end_sample == 12,
          "single-voice retrigger boundaries were merged");

  // Invalid transition chains and insufficient output capacity are atomic.
  VoiceSpan untouched[3] = {{71, 72, 3}, {73, 74, 2}, {75, 76, 1}};
  size_t untouched_count = 88;
  Transition broken[2] = {
    {3, 1, 0, 1},
    {11, 2, 0, 0}
  };
  Require(!BuildVoiceSpans(2, 0, broken, 2, 24, untouched, 3,
                           &untouched_count),
          "disconnected transition chain accepted");
  Require(untouched_count == 88 && untouched[0].begin_sample == 71 &&
          untouched[1].begin_sample == 73,
          "invalid transition chain modified output");
  Require(!BuildVoiceSpans(2, 0, transitions, 2, 12, untouched, 2,
                           &untouched_count),
          "insufficient span capacity accepted");
  Require(untouched_count == 88 && untouched[0].begin_sample == 71,
          "capacity failure modified output");
}

 
void TestPerVoiceExcitationRouting() {
  const float original[12] = {
      0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f,
      0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.2f
  };
  float input[12] = {
      0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f,
      0.7f, 0.8f, 0.9f, 1.0f, 1.1f, 1.2f
  };
  const VoiceSpan spans[3] = {
      {0, 3, 0}, {3, 8, 1}, {8, 12, 2}
  };
  float scratch[12];
  const float expected[3][12] = {
      {0.1f, 0.2f, 0.3f, 0, 0, 0, 0, 0, 0, 0, 0, 0},
      {0, 0, 0, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0, 0, 0, 0},
      {0, 0, 0, 0, 0, 0, 0, 0, 0.9f, 1.0f, 1.1f, 1.2f}
  };
  for (uint8_t voice = 0; voice < 3; ++voice) {
    Require(BuildVoiceExcitation(3, spans, 3, voice, input, scratch, 12),
            "valid per-voice excitation routing rejected");
    for (size_t sample = 0; sample < 12; ++sample) {
      Require(scratch[sample] == expected[voice][sample],
              "excitation sample routed to the wrong voice or offset");
    }
  }

  float untouched[12];
  for (size_t i = 0; i < 12; ++i) untouched[i] = -7.0f;
  const VoiceSpan broken[2] = {{0, 3, 0}, {4, 12, 1}};
  Require(!BuildVoiceExcitation(2, broken, 2, 0, input, untouched, 12),
          "gap in excitation ownership accepted");
  for (size_t i = 0; i < 12; ++i) {
    Require(untouched[i] == -7.0f,
            "invalid excitation routing modified scratch output");
  }

  const VoiceSpan overlap[2] = {{0, 7, 0}, {6, 12, 1}};
  Require(!BuildVoiceExcitation(2, overlap, 2, 0, input, untouched, 12),
          "overlapping excitation ownership accepted");
  const VoiceSpan out_of_range[2] = {{0, 6, 0}, {6, 13, 1}};
  Require(!BuildVoiceExcitation(2, out_of_range, 2, 0, input, untouched, 12),
          "out-of-range excitation ownership accepted");
  Require(!BuildVoiceExcitation(2, spans, 3, 2, input, untouched, 12),
          "voice outside polyphony accepted");
  Require(!BuildVoiceExcitation(3, spans, 3, 0, input, untouched, 0),
          "empty excitation block accepted");
  Require(!BuildVoiceExcitation(3, spans, 3, 0, input, input, 12),
          "in-place excitation routing accepted");
  for (size_t i = 0; i < 12; ++i) {
    Require(untouched[i] == -7.0f,
            "invalid excitation request modified scratch output");
    Require(input[i] == original[i],
            "invalid excitation request modified source input");
  }
}

 
void TestProductPolyphonyExcitationRouting() {
  const uint8_t polyphonies[] = {1, 2, 4};
  const float input[16] = {
      0.125f, 0.25f, 0.375f, 0.5f,
      0.625f, 0.75f, 0.875f, 1.0f,
      1.125f, 1.25f, 1.375f, 1.5f,
      1.625f, 1.75f, 1.875f, 2.0f
  };
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    const uint8_t polyphony = polyphonies[p];
    State state;
    Require(Init(&state, polyphony), "init product polyphony excitation");
    Event events[2] = {
      {3, 1, 48.0f, 52.0f},
      {10, 2, 52.0f, 55.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 57.0f, events, 2, 16, transitions),
            "product polyphony transitions rejected");
    VoiceSpan spans[kMaxEventsPerBlock + 1u] = {};
    size_t span_count = 0;
    Require(BuildVoiceSpans(polyphony, 0, transitions, 2, 16,
                            spans, kMaxEventsPerBlock + 1u, &span_count),
            "product polyphony spans rejected");
    for (uint8_t voice = 0; voice < polyphony; ++voice) {
      float scratch[16];
      Require(BuildVoiceExcitation(polyphony, spans, span_count, voice,
                                   input, scratch, 16),
              "product polyphony excitation routing rejected");
      for (size_t sample = 0; sample < 16; ++sample) {
        bool owned = false;
        for (size_t span = 0; span < span_count; ++span) {
          if (spans[span].voice == voice &&
              sample >= spans[span].begin_sample &&
              sample < spans[span].end_sample) {
            owned = true;
            break;
          }
        }
        Require(scratch[sample] == (owned ? input[sample] : 0.0f),
                "product polyphony excitation sample routed incorrectly");
        Require(input[sample] == 0.125f * static_cast<float>(sample + 1u),
                "per-voice routing modified the shared source input");
      }
    }
  }
}

 
void TestPerVoiceTriggerSelection() {
  const uint8_t polyphonies[] = {2, 4};
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    State state;
    Require(Init(&state, polyphonies[p]), "init trigger-selection state");
    Event source_events[2] = {
      {4, 1, 60.0f, 62.0f},
      {12, 2, 62.0f, 65.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 60.0f, source_events, 2, 20,
                         transitions),
            "build trigger-selection transitions");

    for (uint8_t voice = 0; voice < polyphonies[p]; ++voice) {
      Event selected[2] = {};
      size_t selected_count = 99;
      Require(BuildVoiceTriggerEvents(
                  polyphonies[p], 0, transitions, 2, 20, voice,
                  selected, 2, &selected_count),
              "valid per-voice trigger selection rejected");
      size_t expected_count = 0;
      for (size_t event = 0; event < 2; ++event) {
        if (transitions[event].active_voice == voice) {
          Require(expected_count < selected_count,
                  "incoming voice trigger was omitted");
          Require(selected[expected_count].sample_offset ==
                      transitions[event].sample_offset &&
                  selected[expected_count].source_mask ==
                      transitions[event].source_mask &&
                  selected[expected_count].stable_note ==
                      transitions[event].stable_note &&
                  selected[expected_count].current_note ==
                      transitions[event].current_note,
                  "selected trigger metadata changed");
          ++expected_count;
        }
      }
      Require(selected_count == expected_count,
              "voice received an unrelated trigger");
    }
  }

  Event untouched[1] = {{91, 2, 93.0f, 94.0f}};
  size_t untouched_count = 77;
  Transition invalid[2] = {
    {4, 1, 0, 1, 60.0f, 62.0f},
    {12, 2, 0, 0, 62.0f, 65.0f}
  };
  Require(!BuildVoiceTriggerEvents(2, 0, invalid, 2, 20, 1,
                                   untouched, 1, &untouched_count),
          "broken trigger transition chain accepted");
  Require(untouched_count == 77 && untouched[0].sample_offset == 91,
          "invalid trigger timeline modified caller output");

  Transition valid[2] = {
    {4, 1, 0, 1, 60.0f, 62.0f},
    {12, 2, 1, 0, 62.0f, 65.0f}
  };
  Require(!BuildVoiceTriggerEvents(2, 0, valid, 2, 20, 1,
                                   untouched, 0, &untouched_count),
          "insufficient trigger capacity accepted");
  Require(untouched_count == 77 && untouched[0].sample_offset == 91,
          "capacity failure modified trigger output");
}

void TestPerVoiceNoteTimeline() {
  const uint8_t polyphonies[] = {1, 2, 4};
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    State state;
    Require(Init(&state, polyphonies[p]), "init note timeline");
    Event events[2] = {
      {3, 1, 50.0f, 51.0f},
      {11, 2, 52.0f, 53.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 49.0f, events, 2, 24, transitions),
            "note timeline events rejected");
    VoiceTimeline timeline = {};
    Require(BuildVoiceTimeline(polyphonies[p], 0, transitions, 2, 24,
                               &timeline),
            "valid per-voice timeline rejected");
    Require(timeline.span_count == 3,
            "per-voice timeline lost ownership spans");
    if (polyphonies[p] == 1) {
      Require(timeline.note_change_counts[0] == 4 &&
              timeline.note_changes[0][0].sample_offset == 3 &&
              timeline.note_changes[0][0].note == 50.0f &&
              timeline.note_changes[0][1].sample_offset == 3 &&
              timeline.note_changes[0][1].note == 51.0f &&
              timeline.note_changes[0][2].sample_offset == 11 &&
              timeline.note_changes[0][2].note == 52.0f &&
              timeline.note_changes[0][3].sample_offset == 11 &&
              timeline.note_changes[0][3].note == 53.0f,
              "single-voice stable/current note ordering changed");
    } else if (polyphonies[p] == 2) {
      Require(timeline.note_change_counts[0] == 2 &&
              timeline.note_changes[0][0].sample_offset == 3 &&
              timeline.note_changes[0][0].note == 50.0f &&
              timeline.note_changes[0][1].sample_offset == 11 &&
              timeline.note_changes[0][1].note == 53.0f,
              "two-voice initial/final note transitions missing");
      Require(timeline.note_change_counts[1] == 2 &&
              timeline.note_changes[1][0].sample_offset == 3 &&
              timeline.note_changes[1][0].note == 51.0f &&
              timeline.note_changes[1][1].sample_offset == 11 &&
              timeline.note_changes[1][1].note == 52.0f,
              "two-voice middle note transitions missing");
    } else {
      Require(timeline.note_change_counts[0] == 1 &&
              timeline.note_changes[0][0].sample_offset == 3 &&
              timeline.note_changes[0][0].note == 50.0f,
              "four-voice initial voice stable-note transition missing");
      Require(timeline.note_change_counts[1] == 2 &&
              timeline.note_changes[1][0].sample_offset == 3 &&
              timeline.note_changes[1][0].note == 51.0f &&
              timeline.note_changes[1][1].sample_offset == 11 &&
              timeline.note_changes[1][1].sample_offset == 11 &&
              timeline.note_changes[1][1].note == 52.0f,
              "four-voice middle voice note transitions missing");
      Require(timeline.note_change_counts[2] == 1 &&
              timeline.note_changes[2][0].sample_offset == 11 &&
              timeline.note_changes[2][0].note == 53.0f,
              "four-voice final voice current-note transition missing");
    }
  }

  VoiceTimeline untouched = {};
  untouched.span_count = 77;
  Transition invalid = {3, 1, 0, 1, std::numeric_limits<float>::infinity(), 60.0f};
  Require(!BuildVoiceTimeline(2, 0, &invalid, 1, 24, &untouched),
          "non-finite note transition accepted");
  Require(untouched.span_count == 77,
          "invalid note timeline modified caller output");
}


void TestFrequencyEventNormalization() {
  const uint8_t polyphonies[] = {1, 2, 4};
  for (size_t p = 0; p < sizeof(polyphonies); ++p) {
    State state;
    Require(Init(&state, polyphonies[p]), "init frequency-event timeline");
    Event events[2] = {
      {3, 1, 50.0f, 51.0f},
      {11, 2, 52.0f, 53.0f}
    };
    Transition transitions[2] = {};
    Require(ProcessBlock(&state, 54.0f, events, 2, 24, transitions),
            "frequency-event source timeline rejected");
    VoiceTimeline timeline = {};
    Require(BuildVoiceTimeline(polyphonies[p], 0, transitions, 2, 24,
                               &timeline),
            "frequency-event voice timeline rejected");
    for (uint8_t voice = 0; voice < polyphonies[p]; ++voice) {
      VoiceFrequencyEvent output[kMaxNoteChangesPerVoice] = {};
      size_t count = 99;
      Require(BuildVoiceFrequencyEvents(timeline, voice, output,
                                        kMaxNoteChangesPerVoice, &count),
              "valid frequency-event normalization rejected");
      if (polyphonies[p] == 1) {
        Require(count == 2 && output[0].sample_offset == 3 &&
                output[0].note == 51.0f &&
                output[1].sample_offset == 11 && output[1].note == 53.0f,
                "single-voice same-sample note writes were not collapsed to final values");
      } else if (polyphonies[p] == 2 && voice == 0) {
        Require(count == 2 && output[0].sample_offset == 3 &&
                output[0].note == 50.0f &&
                output[1].sample_offset == 11 && output[1].note == 53.0f,
                "voice zero frequency events changed");
      } else if (polyphonies[p] == 2) {
        Require(count == 2 && output[0].sample_offset == 3 &&
                output[0].note == 51.0f &&
                output[1].sample_offset == 11 && output[1].note == 52.0f,
                "voice one frequency events changed");
      } else if (voice == 0) {
        Require(count == 1 && output[0].sample_offset == 3 &&
                output[0].note == 50.0f,
                "four-voice outgoing note event changed");
      } else if (voice == 1) {
        Require(count == 2 && output[0].sample_offset == 3 &&
                output[0].note == 51.0f &&
                output[1].sample_offset == 11 && output[1].note == 52.0f,
                "four-voice middle voice note events changed");
      } else if (voice == 2) {
        Require(count == 1 && output[0].sample_offset == 11 &&
                output[0].note == 53.0f,
                "four-voice second incoming note event changed");
      } else {
        Require(count == 0, "unused voice unexpectedly received note events");
      }
    }
  }

  VoiceTimeline timeline = {};
  timeline.note_change_counts[0] = 2;
  timeline.note_changes[0][0] = VoiceNoteChange{7, 60.0f};
  timeline.note_changes[0][1] = VoiceNoteChange{6, 61.0f};
  VoiceFrequencyEvent output[2] = {{91, 92.0f}, {93, 94.0f}};
  size_t count = 88;
  Require(!BuildVoiceFrequencyEvents(timeline, 0, output, 2, &count),
          "unordered note changes accepted");
  Require(count == 88 && output[0].sample_offset == 91 &&
          output[1].sample_offset == 93,
          "invalid note changes modified output");
  timeline.note_changes[0][1] = VoiceNoteChange{8, 61.0f};
  Require(!BuildVoiceFrequencyEvents(timeline, 0, output, 1, &count),
          "insufficient frequency-event capacity accepted");
  Require(count == 88 && output[0].sample_offset == 91,
          "capacity failure modified output");
}

void TestThreeVoicePingPatternCompatibility() {
  State state;
  Require(Init(&state, 3), "init three voices");
  Event events[2] = {
    {1, 1, 40.0f, 41.0f},
    {2, 2, 42.0f, 43.0f}
  };
  Transition transitions[2] = {};
  Require(ProcessBlock(&state, 39.0f, events, 2, 8, transitions),
          "three-voice events rejected");
  Require(transitions[0].active_voice == 1 &&
          transitions[1].active_voice == 0,
          "legacy odd-polyphony ping pattern changed");
}

void TestCoincidentSourcesAndValidationAtomicity() {
  State state;
  Require(Init(&state, 4), "init polyphony 4");
  Event merged = {7, 3, 60.0f, 61.0f};
  Transition transition = {};
  Require(ProcessBlock(&state, 60.0f, &merged, 1, 8, &transition),
          "coincident T1/T2 event rejected");
  Require(transition.source_mask == 3 && transition.active_voice == 1,
          "coincident sources were not represented as one transition");

  State before = state;
  Event invalid[2] = {
    {5, 1, 62.0f, 63.0f},
    {4, 2, 64.0f, 65.0f}
  };
  Require(!ProcessBlock(&state, 66.0f, invalid, 2, 8, NULL),
          "unsorted events should be rejected");
  Require(state.active_voice == before.active_voice &&
          state.step_counter == before.step_counter,
          "invalid request mutated scheduler state");
  for (size_t i = 0; i < kMaxVoices; ++i) {
    Require(state.notes[i] == before.notes[i],
            "invalid request mutated voice notes");
  }

  Event out_of_range = {8, 1, 1.0f, 2.0f};
  Require(!ProcessBlock(&state, 0.0f, &out_of_range, 1, 8, NULL),
          "offset equal to block size should be rejected");
  Event bad_mask = {0, 4, 1.0f, 2.0f};
  Require(!ProcessBlock(&state, 0.0f, &bad_mask, 1, 8, NULL),
          "invalid source mask should be rejected");
}

}  // namespace

int main() {
  TestNoEventAndSingleEvent();
  TestOrderedEventsAndPolyphony();
  TestInputOwnershipChangesOnEventSample();
  TestMaterialisedVoiceSpans();
  TestPerVoiceExcitationRouting();
  TestProductPolyphonyExcitationRouting();
  TestPerVoiceTriggerSelection();
  TestPerVoiceNoteTimeline();
  TestFrequencyEventNormalization();
  TestThreeVoicePingPatternCompatibility();
  TestCoincidentSourcesAndValidationAtomicity();
  std::puts("Rings voice-event scheduler tests: PASS");
  return 0;
}
