#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "features/treaty.h"
#include "features/treaty_ui.h"
#include "game/gui.h"

// What the sources of the treaty screens share; the rest of the plugin includes features/treaty_ui.h.
//   loading.cpp  the plugin's .gfx, .gui, message types, texts and treaty CBs
//   dialogs.cpp  a CEU3Dialog of ours
//   options.cpp  what the editor offers, and the names it shows
//   view.cpp     the editor drawn
//   editor.cpp   its clicks and its life; the forced editors and the notices
//   button.cpp   "Propose Treaty" in the diplomacy view

namespace se::features::treaty_ui {

inline bool g_log = false; // treaty_log

// --- loading.cpp ----------------------------------------------------------------------------------------

// Hooks the loading; false (logged) without the .gfx or .gui, which the screens cannot do without.
bool install_loading();

// --- dialogs.cpp ----------------------------------------------------------------------------------------

constexpr uint32_t kDialogSlots = 18; // of CEU3Dialog_vftable
constexpr uint32_t kDialogWindow = 0x04;
constexpr uint32_t kDialogClosed = 0x64;
constexpr uint32_t kDialogState = 0x68; // ours: the C++ state

// A copy of CEU3Dialog's vtable: [0] the RTTI locator, then the slots with ours in 0, 1, 6 and 7.
using DialogVtable = uintptr_t[kDialogSlots + 1];
void build_vtable(DialogVtable& storage, uintptr_t dtor, uintptr_t update, uintptr_t agree,
                  uintptr_t decline);

bool gui_type_exists(uintptr_t owner, const char* type);
// A CEU3Dialog of `type` with `vtable`, `extra` bytes after the base; 0 if the type is unknown.
uintptr_t new_dialog(uintptr_t owner, const char* type, DialogVtable& vtable, size_t extra);
void add_dialog(uintptr_t owner, uintptr_t dialog);
void destroy_dialog_base(uintptr_t dialog, int flags);
bool dialog_active(uintptr_t dialog); // slot 1 of the base
void delete_action(uintptr_t action);

// A CB's icon on `icon` (an iconType of GFX_diplo_wargoal_icons), or hidden for cb 0.
void cb_icon(uintptr_t icon, uintptr_t cb);
void left_shield(uintptr_t window, int country);
void right_shield(uintptr_t window, int country);

// --- The editor -----------------------------------------------------------------------------------------

constexpr const char* kEditorType = "se_treaty_dialog";
constexpr int kTermRows = 8; // se_term_<i> in se_treaty.gui
constexpr int kPickRows = 6; // se_pick_<i>
constexpr int kMaxRows = kTermRows > kPickRows ? kTermRows : kPickRows;
constexpr const char* kMoneyEdit = "se_money_edit"; // editBoxType: the typed amount
constexpr size_t kMoneyDigits = 12;                 // at most 10^12 pounds: no overflow in fixed point
constexpr uintptr_t kMoneyOption = 1;               // in the CB options: the money item
constexpr int64_t kMoneyOne = 32768;

enum Mode { kDemand, kGive }; // kDemand: they give, we gain

struct Editor {
    uintptr_t dialog = 0;
    uintptr_t owner = 0;
    uintptr_t action = 0;
    int me = 0;
    int them = 0;
    uintptr_t invitation = 0; // forced: the pending action that opened it
    int budget = 0;           // forced: its points; 0 = an ordinary editor
    game::Glue glue{};
    std::map<std::string, std::string> texts;
    // children
    uintptr_t window = 0;
    uintptr_t terms[kMaxRows] = {};
    uintptr_t picks[kMaxRows] = {};
    uintptr_t picks_red[kMaxRows] = {}; // se_pick_red_<i>: the same rows with the red frame
    uintptr_t term_icons[kMaxRows] = {};
    uintptr_t pick_icons[kMaxRows] = {};
    uintptr_t term_prev = 0, term_next = 0, term_page_text = 0, mode_demand_text = 0, mode_give_text = 0;
    uintptr_t mode_demand = 0, mode_give = 0, prev = 0, next = 0, back = 0, agree = 0, decline = 0;
    uintptr_t title = 0, terms_label = 0, pick_label = 0, score = 0, acceptance = 0;
    uintptr_t money_edit = 0, money_hint = 0;
    std::string money_typed; // the edit box text last seen
    std::vector<uintptr_t> observed;
    // picker
    Mode mode = kDemand;
    uintptr_t picked_cb = 0; // 0: choosing a CB; kMoneyOption: typing an amount
    int picked_third = 0;    // the third country chosen for picked_cb (CBs with allowed_countries)
    std::vector<int> country_options;
    int page = 0;
    int term_page = 0;
    std::vector<uintptr_t> cb_options;
    std::vector<bool> cb_enabled; // parallel to cb_options: grey when false
    std::vector<uint32_t> province_options;
    bool dirty = true;

    std::string t(const char* key) const {
        auto it = texts.find(key);
        return it == texts.end() ? std::string(key) : it->second;
    }
    int gains() const { return mode == kDemand ? me : them; }
    int gives() const { return mode == kDemand ? them : me; }
};

// options.cpp
std::map<std::string, std::string> editor_texts(); // our texts, the treaty CBs, countries and provinces
std::string cb_name(const Editor& e, uintptr_t cb);
std::string country_name(const Editor& e, int index);
// What a pick or term of `cb` at `province` is called: the province for po_demand_province CBs, else
// the state the term takes.
std::string place_name(const Editor& e, uintptr_t cb, uint32_t province);
std::string option_name(const Editor& e, uintptr_t cb);
void compute_options(Editor& e);
bool choosing_country(const Editor& e);
size_t option_count(const Editor& e);

// view.cpp
void refresh(Editor& e);
int64_t typed_pounds(const std::string& text);

// editor.cpp
bool open_editor(uintptr_t owner, int me, int them, uintptr_t invitation = 0, int budget = 0);
void install_editor(bool log);

// --- button.cpp -----------------------------------------------------------------------------------------

constexpr uint32_t kActionActorIndex = 0x0C;
constexpr uint32_t kActionRecipientIndex = 0x14;
bool install_button(); // false (logged) when the refresh of the actions is not the expected one

} // namespace se::features::treaty_ui
