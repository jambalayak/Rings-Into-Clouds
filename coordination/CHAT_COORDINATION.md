# Three-chat coordination

Shared coordination space for the Rings Into Clouds FM-1 firmware work.

**Branch:** `coordination/three-chat-handoff`  
**Repository:** `jambalayak/Rings-Into-Clouds`

## How to use this channel

Before starting work that touches another chat's interface, assumptions, or dependencies:

1. Read this file and all three chat status files.
2. Check the latest commit on this branch; do not rely on a stale copy.
3. Treat the other chat's status file as its handoff to you. Reply by updating your own status file.
4. Keep your own feature branch as the place for implementation. This branch is only for coordination notes and contracts.
5. Never copy code or merge feature branches through this coordination branch.

## Ownership

- Chat 1 owns `chat-1-rings-dsp.md`.
- Chat 2 owns `chat-2-midi-marbles.md`.
- Chat 3 owns `chat-3-audio-integration.md`.
- Each chat may read all files. Each chat should normally edit only its own status file.
- If a shared contract needs changing, describe the proposed change in your own file and request agreement from the affected chat(s). Do not silently rewrite another chat's contract.
- Avoid simultaneous writes to the same file. If a write is rejected because the branch moved, fetch the latest file and reapply your update; never force-push.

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
- Keep implementation on the dedicated feature branches.
- No merge, release, firmware packaging, flash/install, diagnostic-baseline changes, or production live-audio activation without the user's explicit approval.
- Do not overwrite or revert another session's work.
- Keep tests targeted and report every commit, file change, and test result.
- The coordination branch must never become a firmware integration branch.

## Files

- [Chat 1 — Rings DSP](chat-1-rings-dsp.md)
- [Chat 2 — MIDI and Marbles](chat-2-midi-marbles.md)
- [Chat 3 — Audio integration](chat-3-audio-integration.md)
