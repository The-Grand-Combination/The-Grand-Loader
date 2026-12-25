#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "features/treaty_ui/internal.h"
#include "game/objects.h"
#include "log.h"

// The treaty editor: docs/re/systems/treaties.md ("Screens"), diplomacy.md ("Diplomacy UI").
//
// - The editor is a CEU3Dialog on se_treaty_dialog (interface/se_treaty.gui) with our vtable copy (slots
//   0 dtor, 1 per-frame refresh, 6 send, 7 cancel). Its rows are fixed buttons, paged: the terms
//   (money first, then the CB terms; click = remove) and the picker (Demand / Offer tabs, then money or a
//   treaty CB, then a province, or the amount typed in an edit box: se_money_edit, read each frame from
//   its text widget, edit+0x54, whose std::string is at +0x18).

namespace se::features::treaty_ui {

namespace {

using game::edit_text;
using game::find;
using game::Glue;
using game::kFindButton;
using game::kFindEditBox;
using game::kFindIcon;
using game::kFindTextBox;
using game::observe;
using game::read;

DialogVtable g_editor_vtable;
DialogVtable g_forced_vtable; // the dismantle editor: no way out but sending

Editor* editor_of(uintptr_t dialog) {
    return read<Editor*>(dialog + kDialogState);
}

// Per frame while typing: a changed text sets the treaty's money at once (replacing money either way).
void read_money_edit(Editor& e) {
    if (e.budget < 0 || e.picked_cb != kMoneyOption || !e.money_edit) {
        return;
    }
    std::string text = edit_text(e.money_edit);
    if (text == e.money_typed) {
        return;
    }
    e.money_typed = text;
    int64_t amount = typed_pounds(text) * kMoneyOne;
    treaty::set_money(e.action, e.mode == kGive ? amount : -amount);
    e.dirty = true;
}

void reset_picker(Editor& e) {
    e.page = 0;
    compute_options(e);
    e.dirty = true;
}

void __fastcall on_click(uintptr_t dialog, void*, uintptr_t button) {
    Editor* e = editor_of(dialog);
    if (!e) {
        return;
    }
    if (e->budget < 0 && button != e->term_prev && button != e->term_next) {
        return; // a notice is read only
    }
    for (int i = 0; i < kMaxRows; ++i) {
        if (button == e->terms[i]) {
            size_t money_rows = treaty::money(e->action) != 0 ? 1 : 0;
            size_t row = static_cast<size_t>(e->term_page * kTermRows + i);
            if (row < money_rows) {
                treaty::set_money(e->action, 0);
            } else {
                treaty::remove_term(e->action, row - money_rows);
            }
            reset_picker(*e);
            return;
        }
        if (button == e->picks[i] || (button && button == e->picks_red[i])) {
            size_t index = static_cast<size_t>(e->page * kPickRows + i);
            // A country or a place picked: the term is added and the list stays, without it, for the next
            // one (Back, or an emptied list, returns to the CBs).
            if (choosing_country(*e) && index < e->country_options.size()) {
                e->picked_third = e->country_options[index];
                if (!treaty::cb_needs_province(e->picked_cb)) {
                    treaty::add_term(e->action, {e->picked_cb, e->gains(), e->gives(), 0, e->picked_third});
                    e->term_page = 1 << 20; // show the last page, where the new term is
                    e->picked_third = 0;
                }
            } else if (!e->picked_cb && index < e->cb_options.size() && !e->cb_enabled[index]) {
                return; // grey: nothing to take with it now
            } else if (!e->picked_cb && index < e->cb_options.size()) {
                uintptr_t cb = e->cb_options[index];
                if (cb == kMoneyOption || treaty::cb_needs_province(cb) || treaty::cb_needs_country(cb)) {
                    e->picked_cb = cb;
                    e->picked_third = 0;
                    e->money_typed = edit_text(e->money_edit); // only what is typed from now on counts
                } else {
                    treaty::add_term(e->action, {cb, e->gains(), e->gives(), 0});
                    e->term_page = 1 << 20; // show the last page, where the new term is
                }
            } else if (e->picked_cb && index < e->province_options.size()) {
                treaty::add_term(e->action, {e->picked_cb, e->gains(), e->gives(), e->province_options[index],
                                             e->picked_third});
                e->term_page = 1 << 20; // show the last page, where the new term is
            }
            int page = e->page;
            reset_picker(*e);
            if (e->picked_cb && e->picked_cb != kMoneyOption && option_count(*e) == 0 && e->picked_third &&
                treaty::cb_needs_country(e->picked_cb)) {
                e->picked_third = 0; // this country's places are all taken: back to the countries
                reset_picker(*e);
            }
            if (e->picked_cb && e->picked_cb != kMoneyOption && option_count(*e) == 0) {
                e->picked_cb = 0; // nothing left to pick for this CB
                e->picked_third = 0;
                reset_picker(*e);
            } else if (e->picked_cb && option_count(*e) > 0) {
                e->page = page; // stay where the picked row was (refresh clamps it)
            }
            return;
        }
    }
    if (button == e->mode_give && e->budget) {
        return; // a forced treaty only takes
    }
    if (button == e->mode_demand || button == e->mode_give) {
        e->mode = button == e->mode_demand ? kDemand : kGive;
        e->picked_cb = 0;
        e->picked_third = 0;
        reset_picker(*e);
    } else if (button == e->back) {
        if (e->picked_third && treaty::cb_needs_country(e->picked_cb)) {
            e->picked_third = 0; // from a country's places back to the countries
        } else {
            e->picked_cb = 0;
            e->picked_third = 0;
        }
        reset_picker(*e);
    } else if (button == e->term_prev || button == e->term_next) {
        e->term_page += button == e->term_next ? 1 : -1;
        e->dirty = true;
    } else if (button == e->prev || button == e->next) {
        e->page += button == e->next ? 1 : -1;
        e->dirty = true;
    }
}

// The forced editors, one at a time. show_forced is reached from slot 13 inside GuiOwner_UpdateDialogs'
// walk of the pending list (0x006481D0: it writes action+0x20 = 1 after slot 13 returns, then reads the
// node's next), so nothing may be taken out of that list there: open_next_forced only queues and opens,
// and an invitation it cannot show (the loser gone, or at war again) goes to g_forced_dropped. That list
// is emptied by drop_forced from the editor's per-frame slot 1 (editor_update: the dialogs loop runs
// before the pending walk, in the same function) and from the Impose button (forced_agree), both outside
// the walk. Function-local statics: never built under the loader lock (docs/CODING.md, 1).
uintptr_t g_forced_dialog = 0; // the dismantle editor on screen
using ForcedQueue = std::deque<std::pair<uintptr_t, uintptr_t>>;
ForcedQueue& g_forced_waiting() {
    static ForcedQueue v;
    return v;
} // {gui owner, invitation} to show next
using Dropped = std::vector<std::pair<int, uintptr_t>>;
Dropped& g_forced_dropped() {
    static Dropped v;
    return v;
} // {country, invitation}: to leave its pending list

// Takes the dropped invitations out of their pending lists (which deletes them). Only from a point outside
// GuiOwner_UpdateDialogs' pending walk.
void drop_forced() {
    for (auto [me, invitation] : g_forced_dropped()) {
        if (treaty::is_pending(me, invitation)) {
            treaty::remove_pending(me, invitation);
        }
    }
    g_forced_dropped().clear();
}

uintptr_t __fastcall editor_dtor(uintptr_t dialog, void*, int flags) {
    if (g_forced_dialog == dialog) {
        g_forced_dialog = 0;
    }
    if (Editor* e = editor_of(dialog)) {
        for (uintptr_t b : e->observed) {
            observe(b, &e->glue, false);
        }
        delete_action(e->action);
        delete e;
        *reinterpret_cast<Editor**>(dialog + kDialogState) = nullptr;
    }
    destroy_dialog_base(dialog, flags);
    return dialog;
}

bool __fastcall editor_update(uintptr_t dialog, void*) {
    drop_forced(); // the dialogs loop: outside the pending walk
    Editor* e = editor_of(dialog);
    if (e) {
        read_money_edit(*e);
    }
    if (e && e->dirty) {
        refresh(*e);
    }
    return dialog_active(dialog);
}

void __fastcall editor_agree(uintptr_t dialog, void*) {
    Editor* e = editor_of(dialog);
    if (e && treaty::can_send(e->action)) {
        treaty::send(e->action, e->owner);
    }
    *reinterpret_cast<uint8_t*>(dialog + kDialogClosed) = 1;
}

void __fastcall dialog_close(uintptr_t dialog, void*) {
    *reinterpret_cast<uint8_t*>(dialog + kDialogClosed) = 1;
}

void open_next_forced();

// The dismantle editor's Impose: sends (accepted at once), drops the invitation, opens the next one. When
// the loser is gone or at war again, it only drops the invitation.
void __fastcall forced_agree(uintptr_t dialog, void*) {
    Editor* e = editor_of(dialog);
    if (!e) {
        return;
    }
    bool possible = e->budget > 0 && treaty::possible(e->me, e->them); // a notice (budget < 0) only closes
    if (possible && !treaty::can_send(e->action)) {
        return; // stays open until the terms are fixed
    }
    if (possible) {
        treaty::send(e->action, e->owner);
    }
    if (e->invitation) {
        treaty::remove_pending(e->me, e->invitation); // a button click: outside the pending walk
        e->invitation = 0;
    }
    *reinterpret_cast<uint8_t*>(dialog + kDialogClosed) = 1;
    g_forced_dialog = 0;
    drop_forced();
    open_next_forced();
}

void __fastcall forced_stay(uintptr_t, void*) {} // no way to cancel it

// The window's elements the editor writes to, and our observer on its buttons.
void find_controls(Editor& e) {
    uintptr_t w = read<uintptr_t>(e.dialog + kDialogWindow);
    e.window = w;
    auto button = [&](const std::string& name) {
        uintptr_t b = find(w, kFindButton, name);
        if (b) {
            observe(b, &e.glue, true);
            e.observed.push_back(b);
        } else {
            logf("treaty: %s has no button %s", kEditorType, name.c_str());
        }
        return b;
    };
    for (int i = 0; i < kMaxRows; ++i) {
        if (i < kTermRows) {
            e.terms[i] = button("se_term_" + std::to_string(i));
            e.term_icons[i] = find(w, kFindIcon, "se_term_icon_" + std::to_string(i));
        }
        if (i < kPickRows) {
            e.picks[i] = button("se_pick_" + std::to_string(i));
            e.picks_red[i] = button("se_pick_red_" + std::to_string(i));
            e.pick_icons[i] = find(w, kFindIcon, "se_pick_icon_" + std::to_string(i));
        }
    }
    e.term_prev = button("se_term_prev");
    e.term_next = button("se_term_next");
    e.term_page_text = find(w, kFindTextBox, "se_term_page");
    e.mode_demand_text = find(w, kFindTextBox, "se_mode_demand_text");
    e.mode_give_text = find(w, kFindTextBox, "se_mode_give_text");
    e.mode_demand = button("se_mode_demand");
    e.mode_give = button("se_mode_give");
    e.prev = button("se_pick_prev");
    e.next = button("se_pick_next");
    e.back = button("se_pick_back");
    e.agree = find(w, kFindButton, "AgreeButton");
    e.decline = find(w, kFindButton, "DeclineButton");
    e.title = find(w, kFindTextBox, "Title");
    e.terms_label = find(w, kFindTextBox, "se_terms_label");
    e.pick_label = find(w, kFindTextBox, "se_pick_label");
    e.score = find(w, kFindTextBox, "score");
    e.acceptance = find(w, kFindTextBox, "acceptance");
    e.money_edit = find(w, kFindEditBox, kMoneyEdit);
    e.money_hint = find(w, kFindTextBox, "se_money_hint");
    if (!e.money_edit) {
        logf("treaty: %s has no edit box %s", kEditorType, kMoneyEdit);
    }
}

} // namespace

bool open_editor(uintptr_t owner, int me, int them, uintptr_t invitation, int budget) {
    ensure_message_texts();
    // A notice shows a copy of its own terms; any other editor starts a treaty of its own.
    uintptr_t action = budget < 0 ? treaty::clone(invitation) : treaty::create(me, them);
    if (!action) {
        return false;
    }
    treaty::set_budget(action, budget);
    if (budget > 0) {
        treaty::add_free_terms(action); // a forced treaty starts with them
    }
    uintptr_t dialog =
        new_dialog(owner, kEditorType, budget ? g_forced_vtable : g_editor_vtable, sizeof(Editor*));
    if (!dialog) {
        delete_action(action);
        return false;
    }
    auto* e = new Editor;
    *reinterpret_cast<Editor**>(dialog + kDialogState) = e;
    e->dialog = dialog;
    e->owner = owner;
    e->action = action;
    e->invitation = invitation;
    e->budget = budget;
    e->me = me;
    e->them = them;
    game::init_glue(e->glue, dialog, &on_click);

    e->texts = editor_texts();
    find_controls(*e);
    left_shield(e->window, me);
    right_shield(e->window, them);
    reset_picker(*e);
    refresh(*e);
    add_dialog(owner, dialog);
    if (budget) {
        g_forced_dialog = dialog;
    }
    if (g_log) {
        logf("treaty: editor %d -> %d (%u treaty CBs%s)", me, them,
             static_cast<unsigned>(treaty::treaty_cbs().size()),
             budget > 0   ? ", forced"
             : budget < 0 ? ", notice"
                          : "");
    }
    return true;
}

namespace {

void open_next_forced() {
    while (!g_forced_dialog && !g_forced_waiting().empty()) {
        auto [owner, invitation] = g_forced_waiting().front();
        g_forced_waiting().pop_front();
        // A dismantle invitation is in the winner's (the actor's) pending list; a notice in the loser's.
        bool notice = treaty::is_notice(invitation);
        int me = read<int>(invitation + (notice ? kActionRecipientIndex : kActionActorIndex));
        int them = read<int>(invitation + (notice ? kActionActorIndex : kActionRecipientIndex));
        if (!treaty::is_pending(me, invitation)) {
            continue; // already dealt with
        }
        if (!notice && !treaty::possible(me, them)) {
            g_forced_dropped().emplace_back(me, invitation); // the loser is gone, or at war again: dropped
            continue;                                        // later, outside the pending walk (drop_forced)
        }
        open_editor(owner, me, them, invitation, treaty::budget(invitation));
    }
}

} // namespace

// From slot 13, inside the pending walk: queues, and opens the editor when none is open (as the vanilla
// slot 13 adds its dialog there); frees nothing (see g_forced_dropped).
void show_forced(uintptr_t owner, uintptr_t invitation) {
    g_forced_waiting().emplace_back(owner, invitation);
    open_next_forced();
}

void install_editor(bool log) {
    g_log = log;
    build_vtable(g_forced_vtable, reinterpret_cast<uintptr_t>(&editor_dtor),
                 reinterpret_cast<uintptr_t>(&editor_update), reinterpret_cast<uintptr_t>(&forced_agree),
                 reinterpret_cast<uintptr_t>(&forced_stay));
    build_vtable(g_editor_vtable, reinterpret_cast<uintptr_t>(&editor_dtor),
                 reinterpret_cast<uintptr_t>(&editor_update), reinterpret_cast<uintptr_t>(&editor_agree),
                 reinterpret_cast<uintptr_t>(&dialog_close));
}

} // namespace se::features::treaty_ui
