#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13O factory Sky routing data and backward-compatible record encoder.

This is the factory authoring half of Stage 13O, NOT a firmware overlay on
its own. Do not apply until the native audio route and user save/restore
decoder are implemented and tested. The Stage 13N firmware is unchanged.
"""
import json
import re
from collections import Counter
from pathlib import Path

R1, R2, DRUMS = 1, 2, 4
LEGACY = R1 | R2
# 1-based factory identity, exact name, selected inputs, musical intent.
# Preserve all other parameters, sequences, sound levels and global Sky gate.
ASSIGNMENTS = (
    (7, "Feedback Alley", R2, "Keep the cello-like attack clear; recycle the higher string response."),
    (13, "Fractured Memory", R1, "Granulate the foreground strings while retaining a dry companion."),
    (18, "Tape Ruins", R1, "Weather the main voice; preserve the low octave underpinning."),
    (22, "Iron Teeth", DRUMS, "Keep the metallic strikes defined; feed percussion into short metallic repeats."),
    (24, "Static Bloom", R1 | DRUMS, "Fragment FM shards and percussion while the second voice anchors the pitch."),
    (26, "Broken Circuit", R1 | R2 | DRUMS, "Chop and recycle the entire ratcheted rhythmic texture."),
    (33, "Shattered Glass", R1, "Scatter bright modal fragments but retain a clear upper companion."),
    (36, "Pocket Wire", R2, "Keep the swung bass and drums dry; echo the octave response."),
    (49, "Clap Theory", DRUMS, "Granulate the ratcheted claps and hats without smearing the bass."),
    (50, "Golden Meter", R2 | DRUMS, "Stretch the upper string and percussion around an articulate low pulse."),
    (54, "Chrome Sunset", R2, "Stretch the soft octave strings; keep the major-seventh arpeggio articulated."),
    (56, "Laser Arcade", R1, "Scatter the bright FM arpeggio while preserving the second voice and drums."),
    (57, "VHS Memory", R1 | R2 | DRUMS, "Give the whole half-time arrangement a gentle warped-tape wash."),
    (60, "Digital Romance", R2, "Echo the higher answer while keeping the major arpeggio focused."),
)
RECORD_SIZE = 1184
MFX_OFFSET = 1101  # Existing Stage 13H compile-time ABI assertion.
# Existing MFX mode/mix/character all use values 0..100, so bit 7 of
# each byte is unused. Store deviation from LEGACY, not the absolute
# mask: existing factory and user records decode to R1+R2, drums bypass.
# New native restore must clear bit 7 on *each* FX parameter before
# existing mode migration/validation and decode the route bits independently.
# Older binaries are not guaranteed to understand newly saved route bits.

def masks_for_names(names):
    assert len(names) == len(set(names)) == 64
    masks = [LEGACY] * 64
    for slot, name, mask, _ in ASSIGNMENTS:
        assert 1 <= slot <= 64 and names[slot - 1] == name, (slot, name)
        assert masks[slot - 1] == LEGACY and 0 <= mask <= 7 and mask != LEGACY
        masks[slot - 1] = mask
    assert sum(m != LEGACY for m in masks) == 14
    return masks

def encode_record(record, mask):
    assert len(record) == RECORD_SIZE and 0 <= mask <= 7
    data = bytearray(record)
    for i in range(3):
        value = data[MFX_OFFSET + i] & 0x7f
        assert value <= 100
        data[MFX_OFFSET + i] = value | (((mask ^ LEGACY) >> i & 1) << 7)
    return bytes(data)

def decode_record(record):
    assert len(record) == RECORD_SIZE
    return LEGACY ^ sum(((record[MFX_OFFSET + i] >> 7) & 1) << i for i in range(3))

def factory_data_only(source):
    """Apply only *after* native decoder, consumer routing, and test harness exist."""
    m = re.search(r'rs_factory_names\[64\]=\{([^\n]+)\};', source)
    assert m, "factory names missing"
    names = json.loads("[" + m[1] + "]")
    masks = masks_for_names(names)
    matches = list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}', source))
    assert len(matches) == 64
    old = [bytes(map(int, m[1].split(","))) for m in matches]
    assert all(len(b) == RECORD_SIZE and decode_record(b) == LEGACY for b in old)
    new = [encode_record(b, mask) for b, mask in zip(old, masks)]
    assert [i+1 for i, (a,b) in enumerate(zip(old,new)) if a != b] == sorted(x[0] for x in ASSIGNMENTS)
    assert [decode_record(b) for b in new] == masks
    # All altered bytes are only the three high bits. Existing FX values,
    # notes, controls, storage size, and all 50 unselected records stay exact.
    for a,b in zip(old,new):
        assert all(x == y or (MFX_OFFSET <= i < MFX_OFFSET+3 and x ^ y == 128)
                   for i,(x,y) in enumerate(zip(a,b)))
    for i,m in reversed(list(enumerate(matches))):
        if old[i] != new[i]:
            source = source[:m.start(1)] + ",".join(map(str,new[i])) + source[m.end(1):]
    return source

def self_test(names):
    masks = masks_for_names(names)
    # Exercise all eight route masks and the complete range of stored FX
    # values without altering the other 1181 record bytes.
    for mask in range(8):
        for value in range(101):
            b = bytearray([0x5a] * RECORD_SIZE)
            b[MFX_OFFSET:MFX_OFFSET+3] = bytes((value,100-value,value))
            raw = bytes(b)
            assert decode_record(raw) == LEGACY
            encoded = encode_record(raw,mask)
            assert decode_record(encoded) == mask
            assert encode_record(encoded,LEGACY) == raw
            assert encode_record(encoded,mask) == encoded
    print("STAGE13O DATA PASS: all eight route masks; 14 selected factory slots; 50 unchanged")
    print(dict(Counter(masks)))

if __name__ == "__main__":
    # Read the Stage 13N factory identities without importing its DSP/build tools.
    import ast
    p=Path(__file__).with_name("stage13n_safe_presets.py")
    node=ast.parse(p.read_text())
    names=next(ast.literal_eval(a.value) for a in node.body if isinstance(a,ast.Assign)
               and any(isinstance(t,ast.Name) and t.id=="BASE_NAMES" for t in a.targets))
    # Verify the actual Stage 13N authored names, including both new drones.
    drones=next(a.value for a in node.body if isinstance(a,ast.Assign)
                and any(isinstance(t,ast.Name) and t.id=="DRONES" for t in a.targets))
    for call in drones.elts:
        fields={k.arg:ast.literal_eval(k.value) for k in call.keywords
                if k.arg in ("slot","old","name")}
        assert names[fields["slot"]-1]==fields["old"]
        names[fields["slot"]-1]=fields["name"]
    self_test(names)
