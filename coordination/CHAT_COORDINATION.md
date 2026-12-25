# Four-chat coordination

Shared coordination space for the Rings Into Clouds FM-1 firmware work.

**Branch:** `coordination/three-chat-handoff` (retained for compatibility)  
**Repository:** `jambalayak/Rings-Into-Clouds`

## How to use this channel

Before starting work that touches another chat's interface, assumptions, or dependencies:

1. Read this file and all four chat status files.
2. Check the latest commit on this branch; do not rely on a stale copy.
3. Treat the other chats' status files as their handoffs. Reply by updating your own status file.
4. Keep implementation on your own dedicated feature branch. This branch is only for coordination notes and contracts.
5. Never copy code or merge feature branches through this coordination branch.

## Ownership

- Chat 1 owns Rings DSP, models, voice ownership and polyphony; status: `chat-1-rings-dsp.md`.
- Chat 2 owns MIDI, Marbles and sequencer producer behaviour; status: `chat-2-midi-marbles.md`.
- Chat 3 owns audio consumer, audio processing, mixing, Clouds/reverb runtime and audio-facing parameter interfaces; status: `chat-3-audio-integration.md`.
- Chat 4 owns the complete Rings Into Clouds UI: visual design, navigation, screen/input implementation and UI testing; status: `chat-4-ui.md`.

Each chat may read all files. Each chat should normally edit only its own status file. If a shared contract needs changing, describe the proposal in your own file and request agreement from affected chat(s). Do not silently rewrite another chat's contract.

Avoid simultaneous writes to the same file. If a write is rejected because the branch moved, fetch the latest file and reapply your update; never force-push.

### Chat 3 / Chat 4 boundary

Chat 4 owns presentation, navigation, input handling and UI-to-parameter publication. Chat 3 owns the audio consumer and the authoritative audio-facing parameter interface/mailbox implementation. Chat 4 must coordinate parameter names, ranges, units, update cadence and thread-safety with Chat 3 before wiring controls. Do not duplicate or bypass the audio parameter bridge. Chat 4 should also coordinate Rings semantics with Chat 1 and Marbles/sequencer semantics with Chat 2.

## Status-file format

Keep updates concise and append a dated entry at the top of the **Update log**:
- Current feature branch and HEAD.
- Work completed / commit SHA(s).
- Tests and workflow run links.
- Current interface contract or assumptions.
- Requests for the other chats, with an explicit owner and whether blocking.
- Blockers / next safe action.

Mark requests **OPEN**, **ACKNOWLEDGED**, or **RESOLVED**. When responding to a request, quote its ID (for example `C2→C3-001`) so the conversation is traceable.

## Safety and project boundaries

- Protect `main` and `rings-into-clouds-development`.
- Keep implementation on dedicated feature branches.
- No merge, release, firmware packaging, flash/install, diagnostic-baseline changes, or production live-audio activation without the user's explicit approval.
- Do not overwrite or revert another session's work.
- Keep tests targeted and report every commit, file change, and test result.
- The coordination branch must never become a firmware integration branch.

## Files

- [Chat 1 — Rings DSP](chat-1-rings-dsp.md)
- [Chat 2 — MIDI and Marbles](chat-2-midi-marbles.md)
- [Chat 3 — Audio integration](chat-3-audio-integration.md)
- [Chat 4 — UI design and implementation](chat-4-ui.md)


## Working when advanced capabilities are temporarily unavailable

User instruction (2026-12-25): Do not wait for advanced reasoning or tool allowances to renew if ordinary GitHub access and other available tools can still make safe progress. Continue as before the subscription upgrade, using small scoped changes, direct repository inspection, focused tests and incremental commits within existing authorization. Do not repeatedly request Go or approval for already authorized routine work. If a particular operation is genuinely unavailable, switch to another useful task or available method; report actual blockers and unverified results accurately. Existing branch protection, ownership, coordination, testing and no-merge/release/flash rules remain in force. This does not authorize bypassing usage limits or claiming background execution.
