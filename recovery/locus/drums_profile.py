#!/usr/bin/env python3
"""Stage 4: audio-worker-owned drum track and separate master send."""
import argparse
from pathlib import Path
import re
import master_reverb_profile as master
sky = master.sky
rep = sky.replace

def drum_source():
    # The original helpers and voices are private to this translation unit.
    # This avoids a new native build unit, or untracked generated source files.
    out = []
    for name in ("drum_tables.h", "drum_helpers.h", "drum_voice.c", "drum_track.h"):
        src = (Path(__file__).parent / "drums" / name).read_text()
        out.append(re.sub(r'^#include .*\n', '', src, flags=re.M))
    return "namespace rs_drums {\n" + "\n".join(out) + "\n#undef CTL\n#undef CTL_LOG2\n#undef DV_P16\n#undef DV_KITOF\n#undef DV_KTYPE\n#undef DV_NKIT\n#undef DV_NOISE\n#undef DV_QUIET\n#undef DV_SEED\n}\n"

def expected(root):
    files = master.expected(root)
    engine, app, header = (files[p] for p in (sky.ENGINE, sky.APP, sky.HEADER))
    engine = rep(engine, "#include <new>", "#include <new>\n#include <string.h>")
    engine = rep(engine, "static MasterReverb master_reverb FW_POOL;",
        "static MasterReverb master_reverb FW_POOL;\n" + drum_source() + """
// Drum state is in RAM, not the nearly full POOL. Only the ordered mix worker
// touches its lane state. The event producer and batch snapshot never render it.
static rs_drums::rs_drums_t drum_track;
static int32_t drum_pcm[kTick];
static unsigned drum_kit;
static float drum_send, drum_level;
static const uint32_t kDrumEvents = 16;
static uint16_t drum_events[kDrumEvents];
static volatile uint32_t drum_w, drum_r;
""")
    engine = rep(engine, "  uint8_t master_on, master_monitor;", """  uint8_t master_on, master_monitor;
  uint8_t drum_velocity[8], drum_kit;
  float drum_amount, drum_volume;""")
    engine = rep(engine, "  lt->master_monitor = le_rev_monitor;", """  lt->master_monitor = le_rev_monitor;
  lt->drum_kit = static_cast<uint8_t>(le_drum_kit);
  lt->drum_amount = lt->master_on ? le_drum_send * 0.001f : 0.f;
  lt->drum_volume = le_drum_volume * 0.001f;
  for (unsigned j=0;j<8;++j) lt->drum_velocity[j]=0;
  // Batch at most one hit per lane per tick. Preserve repeat hits in FIFO order.
  const uint32_t end = drum_w;
  while (drum_r != end) {
    const uint16_t e = drum_events[drum_r % kDrumEvents];
    const unsigned lane = e & 7u;
    if (lt->drum_velocity[lane]) break;
    lt->drum_velocity[lane] = static_cast<uint8_t>(e >> 3);
    drum_r = drum_r + 1;
  }""")
    engine = rep(engine, "volatile int16_t le_rev_monitor;", """volatile int16_t le_rev_monitor;
volatile int16_t le_drum_kit, le_drum_send, le_drum_volume;
volatile uint32_t le_drum_dropped, le_drum_ticks;""")
    engine = rep(engine, "  master_reverb.Reset();", """  master_reverb.Reset();
  rs_drums::rs_drums_init(&drum_track, 0);
  drum_kit = 0;
  drum_send = 0.f;
  drum_level = 0.8f;
  le_drum_kit = 0; le_drum_send = 0; le_drum_volume = 800;
  drum_w = drum_r = le_drum_dropped = le_drum_ticks = 0;""")
    engine = rep(engine, "void le_event(uint32_t flags, int32_t note) {", """void le_drum_hit(uint32_t lane, uint32_t velocity) {
  if (lane >= 8 || velocity == 0 || velocity > 127) return;
  if (drum_w - drum_r >= kDrumEvents) { ++le_drum_dropped; return; }
  drum_events[drum_w % kDrumEvents] = static_cast<uint16_t>((velocity << 3) | lane);
  RING_PUBLISH();
  drum_w = drum_w + 1;
}

void le_event(uint32_t flags, int32_t note) {""")
    # Keep FDN math bit-exact for zero auxiliary input; the same delay and
    # feedback are used for either source. A drum-only send wakes cold bypass.
    engine = rep(engine,
        "float decay,float* out_l,float* out_r) {",
        "float decay,float* out_l,float* out_r,float drum_input=0.f) {")
    engine = rep(engine, "if(cold && send==0.f)", "if(cold && send==0.f && drum_input==0.f)")
    engine = rep(engine, "const float in[2]={l*send,r*send};",
        "float in[2]={l*send,r*send};\n    if(drum_input!=0.f) { in[0]+=drum_input; in[1]+=drum_input; }")
    engine = rep(engine, "    const uint32_t stamp = fw_ticks();\n    for (int i = 0; i < kTick; ++i) {", """    const uint32_t drum_stamp = fw_ticks();
    // Kit changes take effect on the next hit, not in the middle of a tail.
    bool hit=false, drum_active=false;
    for (unsigned j=0;j<8;++j) hit |= lt.drum_velocity[j]!=0;
    if (hit && drum_kit != lt.drum_kit) {
      rs_drums::rs_drums_init(&drum_track, lt.drum_kit);
      drum_kit=lt.drum_kit;
    }
    for (unsigned j=0;j<8;++j) {
      // Closed hat wins if both are pressed on the same tick.
      if(lt.drum_velocity[j] && !(j==4 && lt.drum_velocity[3]))
        rs_drums::rs_drums_hit(&drum_track,j,lt.drum_velocity[j]);
      drum_active |= drum_track.voice[j].live || drum_track.voice[j].trig;
    }
    if(drum_active) rs_drums::rs_drums_render(&drum_track,drum_pcm);
    else { drum_send=lt.drum_amount; drum_level=lt.drum_volume; }
    // Full block DSP/dispatch time in the same timer units as REVt.
    le_drum_ticks=fw_ticks()-drum_stamp;
    const uint32_t stamp=fw_ticks();
    for (int i = 0; i < kTick; ++i) {""")
    engine = rep(engine,
        "      master_reverb.Process(rev_l, rev_r, lt.master_amount, lt.master_decay, &wet_l, &wet_r);",
        """      float drum=0.f;
      if(drum_active) {
        drum_send += (lt.drum_amount-drum_send)*(1.f/240.f);
        if(lt.drum_amount==0.f && drum_send<0.000001f) drum_send=0.f;
        drum_level += (lt.drum_volume-drum_level)*(1.f/240.f);
        drum=MasterReverb::Guard(drum_pcm[i]*(0.25f/32768.f)*drum_level);
      }
      const float drum_input = drum*drum_send;
      master_reverb.Process(rev_l, rev_r, lt.master_amount, lt.master_decay, &wet_l, &wet_r, drum_input);
      if(drum!=0.f) {
        const float dry_drum=drum*(1.f-0.65f*drum_send*drum_send);
        rev_dry[0][i]+=dry_drum;
        rev_dry[1][i]+=dry_drum;
      }""")
    header = rep(header, "extern volatile int16_t le_rev_monitor;", """extern volatile int16_t le_drum_kit, le_drum_send, le_drum_volume;
extern volatile uint32_t le_drum_dropped, le_drum_ticks;
void le_drum_hit(uint32_t lane, uint32_t velocity); /* main loop only */
extern volatile int16_t le_rev_monitor;""")
    # EDIT on HOME opens the drum page; HOME returns to Resonator.
    # No existing buttons or MIDI/sequence routes are reassigned.
    for a,b in [
        ("P_GLOBAL, P_VIS, P_COUNT", "P_GLOBAL, P_VIS, P_DRUM, P_COUNT"),
        ("A_REV_MON };", "A_REV_MON, A_DRUM_KIT, A_DRUM_VOLUME, A_DRUM_SEND };"),
        ("    PRM_COUNT\n};", "    D_KIT, D_VOLUME, D_SEND,\n    PRM_COUNT\n};"),
        ('static const prm_t PRM[PRM_COUNT] = {', 'static const char* const N_DRUM_KIT[] = { "STD","80","10","66","55","77","DEEP","TIGHT","PERC" };\nstatic const prm_t PRM[PRM_COUNT] = {\n    [D_KIT] = { "KIT", B_APP, A_DRUM_KIT, F_ENUM, 0, 8, 1, N_DRUM_KIT },\n    [D_VOLUME] = { "LEVEL", B_APP, A_DRUM_VOLUME, F_PCT, 0, 1000, 10, 0 },\n    [D_SEND] = { "REV SEND", B_APP, A_DRUM_SEND, F_PCT, 0, 1000, 10, 0 },'),
        ("    [P_VIS] = { -1, -1, -1, -1, -1, -1, -1 },", "    [P_VIS] = { -1, -1, -1, -1, -1, -1, -1 },\n    [P_DRUM] = { D_KIT, D_VOLUME, D_SEND, -1, -1, -1, -1 },"),
        ('"CHANCE", "GLOBAL", "" };', '"CHANCE", "GLOBAL", "", "DRUMS" };'),
        ("    case A_REV_MON: return", "    case A_DRUM_KIT: return le_drum_kit;\n    case A_DRUM_VOLUME: return le_drum_volume;\n    case A_DRUM_SEND: return le_drum_send;\n    case A_REV_MON: return"),
        ("    case A_REV_MON: le_rev_monitor", "    case A_DRUM_KIT: le_drum_kit = (int16_t)v; break;\n    case A_DRUM_VOLUME: le_drum_volume = (int16_t)v; break;\n    case A_DRUM_SEND: le_drum_send = (int16_t)v; break;\n    case A_REV_MON: le_rev_monitor"),
        ('    else if (page == P_LOC_A || page == P_LOC_B)\n        str_cpy(s, le_sky_enabled', '    else if (page == P_RES)\n        str_cpy(s, "EDIT: DRUMS", sizeof s);\n    else if (page == P_DRUM)\n        str_cpy(s, "HOME: RES", sizeof s);\n    else if (page == P_LOC_A || page == P_LOC_B)\n        str_cpy(s, le_sky_enabled'),
        ("static void draw_page(void)", """static void draw_drums(void)
{
    cv_begin(240, VIS_H, C_BG);
    cv_text(0, 0, &FONT_S, "WHITE KEYS 1-8", C_GRAY);
    cv_text(0, 22, &FONT_S, "KICK SNARE CLAP HAT CL", C_WHITE);
    cv_text(0, 44, &FONT_S, "HAT OP TOM RIM BELL", C_WHITE);
    diag_value(0, 66, "DROP ", le_drum_dropped);
    diag_value(120, 66, "DRUMt ", le_drum_ticks);
    cv_blit(0, VIS_Y);
}

static void draw_page(void)"""),
        ("        case P_GLOBAL: draw_global(); break;", "        case P_GLOBAL: draw_global(); break;\n        case P_DRUM: draw_drums(); break;"),
        ("    /* the transport, freeze, save */", "    if (page == P_RES && (in->pressed & FW_BIT(FW_BTN_EDIT))) page = P_DRUM;\n    /* the transport, freeze, save */"),
        ("    if (page == P_SEQ)\n        seq_keys(in);\n    else {", """    if (page == P_SEQ)
        seq_keys(in);
    else if (page == P_DRUM) {
        for (uint32_t lane=0;lane<8;++lane)
            if (in->keys_pressed & FW_BIT(WHITE[lane])) le_drum_hit(lane, 110);
    } else {"""),
    ]:
        app = rep(app,a,b)
    files[sky.ENGINE], files[sky.APP], files[sky.HEADER] = engine, app, header
    return files

def verify(root, apply=False):
    if apply:
        master.verify(root)
        for path,data in expected(root).items(): (root/path).write_bytes(data)
    for path,data in expected(root).items(): assert (root/path).read_bytes()==data,path
    storage=sky.storage
    git=sky.stage1.git
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    assert set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines()) == set(expected(root))|{storage.PATH}
    assert not git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host")
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("root",type=Path)
    p.add_argument("--apply",action="store_true")
    a=p.parse_args()
    verify(a.root.resolve(),a.apply)
