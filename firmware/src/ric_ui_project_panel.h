/* SPDX-License-Identifier: GPL-3.0-only
 * RIC Project page input. Shared verbatim by production panel and host regressions.
 * Included after core, panel, legacy UI prototypes and ric_ui_project_state.h.
 */
#ifndef RIC_UI_PROJECT_PANEL_H
#define RIC_UI_PROJECT_PANEL_H
enum { RIC_PROJECT_IDLE, RIC_PROJECT_SAVE, RIC_PROJECT_LOAD };

static uint8_t ric_ui_project_slot(void)
{
    return (uint8_t)clamp(song.g[G_SLOT] - 1, 0, 3);
}

static void ric_ui_project_redraw(void)
{
    ric_ui.draw_dirty = 1u;
    ui.force = 1u;
}

static int ric_ui_project_ready(void)
{
    if (transport_busy()) {
        ui_message("STOP TRANSPORT");
        return 0;
    }
    if (fm1_in.notes || trk[PROJ_TRACK_RINGS].nheld || trk[PROJ_TRACK_DRUMS].nheld) {
        ui_message("RELEASE KEYS");
        return 0;
    }
    return 1;
}

/* Return 1 when the Project page owns this input frame. A physical SAVE edge
 * from another page only opens the page, even if a second button is held. */
static int ric_ui_project_dispatch(uint32_t pressed, int32_t select_delta, int32_t k1_delta)
{
    uint32_t save = 1u << panel.btn[B_SAVE], confirm = 1u << panel.btn[B_OCTUP];
    uint32_t cancel = 1u << panel.btn[B_OCTDN], home = 1u << panel.btn[B_HOME];
    uint32_t play = 1u << panel.btn[B_PLAY];
    if (ric_ui.page != RIC_UI_PROJECT) {
        if (!(pressed & save)) return 0;
        ric_ui.page = RIC_UI_PROJECT;
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        song.g[G_SLOT] = (int16_t)(ric_ui_project_slot() + 1u);
        ui.entry_open = 0;
        ric_ui_project_redraw();
        return 1;
    }

    /* Home always exits. A chord is not a confirmation. */
    if (pressed & home) {
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        ric_ui.page = RIC_UI_PERFORMANCE;
        ric_ui_project_redraw();
        return 1;
    }
    if ((pressed && (pressed & (pressed - 1u))) || (pressed & cancel)) {
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        ric_ui_project_redraw();
        return 1;
    }
    if (pressed == play) {
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        transport_req = (song.playing || transport_req == 1u) ? 2u : 1u;
        ric_ui_project_redraw();
        return 1;
    }
    /* A slot move invalidates an armed operation; never let a simultaneous
     * button press act on the newly selected slot. */
    if (select_delta || k1_delta) {
        int32_t delta = select_delta ? select_delta : k1_delta;
        song.g[G_SLOT] = (int16_t)(ric_ui_int_step(ric_ui_project_slot(), delta, 0, 3) + 1);
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        ric_ui_project_redraw();
        return 1;
    }
    if (!pressed) return 1;
    if (pressed != save && pressed != confirm) {
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        ric_ui_project_redraw();
        /* Dedicated page buttons still navigate normally, but never confirm. */
        uint32_t pages = (1u << panel.btn[B_ENV]) | (1u << panel.btn[B_SCL]) |
                         (1u << panel.btn[B_LFO]) | (1u << panel.btn[B_SEQ]) |
                         (1u << panel.btn[B_EDIT]) | (1u << panel.btn[B_FX]) |
                         (1u << panel.btn[B_GLO]);
        return !(pressed & pages);
    }
    uint8_t slot = ric_ui_project_slot();
    if (ric_ui.project_pending != RIC_PROJECT_IDLE) {
        uint8_t op = ric_ui.project_pending;
        ric_ui.project_pending = RIC_PROJECT_IDLE;
        ric_ui_project_redraw();
        if (pressed != confirm || slot != ric_ui.project_pending_slot || !ric_ui_project_ready())
            return 1;
        /* Recheck occupancy after the prompt (e.g. editor changes). */
        if ((uint8_t)!!project_used(slot) != ric_ui.project_pending_used) {
            ui_message("SLOT CHANGED");
            return 1;
        }
        if (op == RIC_PROJECT_LOAD && !ric_ui.project_pending_dirty && proj_changed()) {
            ui_message("CHANGES MADE");
            return 1;
        }
        if (op == RIC_PROJECT_SAVE)
            (void)project_save(slot);
        else if (op == RIC_PROJECT_LOAD && project_used(slot))
            project_load(slot);
        return 1;
    }
    ric_ui_project_redraw();
    if (!ric_ui_project_ready()) return 1;
    uint8_t used = (uint8_t)!!project_used(slot);
    if (pressed == confirm && !used) {
        ui_message("EMPTY SLOT");
        return 1;
    }
    ric_ui.project_pending = pressed == save ? RIC_PROJECT_SAVE : RIC_PROJECT_LOAD;
    ric_ui.project_pending_slot = slot;
    ric_ui.project_pending_used = used;
    ric_ui.project_pending_dirty = (uint8_t)!!proj_changed();
    return 1;
}
#endif
