#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "config.h"
#include "features/treaty.h"
#include "game/effects.h"
#include "game/objects.h"
#include "game/script.h"
#include "game/script_text.h"
#include "hooks/memory.h"

// What the sources of the treaty feature share. Nothing outside features/treaty/ and features/treaty.cpp
// includes this: the rest of the plugin goes through features/treaty.h.

namespace se::features::treaty_impl {

using game::GameString;
using game::read;
using game::kEffectSlots;  // the factory hook and the slots: game/effects.h
using game::game_delete;
using game::game_new;
using game::read_file;
using game::script_words;

constexpr int kPoAnnex = 0x8A1;
constexpr uint32_t kCbCanUse = 0x20;           // vt slot: bool (CEventScope*)
constexpr int kPoTransferProvinces = 0x8A7;
constexpr int kPoColony = 0xA4C;
constexpr uint32_t kCbAllowedStatesChildren = 0xA8;     // allowed_states (CAndTrigger +0xA0): children vector
constexpr uint32_t kCbAllowedCountriesChildren = 0xE0;  // allowed_countries (+0xD8): children vector
constexpr uint32_t kCbAllAllowedStates = 0x1DC;         // u8

// Diplomatic actions
constexpr uint32_t kCreateByType = 0x0090E850;  // cdecl (int token) -> action

constexpr uint8_t kCreateByTypeEntry[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
constexpr uint32_t kSlotCount = 38;
constexpr uint32_t kActorIndex = 0x0C;
constexpr uint32_t kRecipientIndex = 0x14;
constexpr uint32_t kFlags = 0x44;   // offer+0x1C: vector<int>, parallel to the goals
constexpr uint32_t kGoals = 0x64;   // offer+0x3C: vector<CWarGoal> (0x40 each)
constexpr uint32_t kMoney = 0x98;   // ours: i64, actor -> recipient
constexpr uint32_t kBudget = 0xA0;  // ours: points of a forced (dismantle) treaty; 0 = an ordinary one
constexpr int kNoticeBudget = -1;   // ... or: the terms an AI imposed on a human, shown to it (never sent)

// The AI's pending proposals: the type switch
constexpr uint32_t kAiTypeSwitch = 0x00820EBB;  // MOV EAX,[ESI]; MOV EDX,[EAX+0x20]; MOV ECX,ESI

constexpr uint8_t kAiTypeSwitchBytes[] = {0x8B, 0x06, 0x8B, 0x50, 0x20, 0x8B, 0xCE};
constexpr uint32_t kAiChanceDone = 0x0082102B;  // CMP EAX, 0x32: the chance decides

// War goals
constexpr uint32_t kWarGoalSize = 0x40;

constexpr uint32_t kGoalCb = 0x0C;
constexpr uint32_t kGoalThirdIndex = 0x14;
constexpr uint32_t kGoalActorIndex = 0x1C;
constexpr uint32_t kGoalReceiverIndex = 0x24;
constexpr uint32_t kGoalProvince = 0x28;

// Countries, provinces, world
constexpr uint32_t kRelationWar = 0x34;

// Command queue: gui owner vt[0x44]() -> +0x38 session, vt[0x18](command)
constexpr uint32_t kOwnerSessionOwner = 0x44;

constexpr int64_t kMoneyOne = 32768;  // 1.0 in the treasury's fixed point

// The dismantle effects: `dismantle = TAG` (the scope dismantles TAG), `dismantled_by = TAG` (TAG dismantles
// the scope; in a CB's on_po_accepted the scope is the loser and THIS the goal's holder), each with a _gw
// form (treaty_dismantle_gw% of the points).
struct DismantleEffect {
    const char* keyword;
    bool gw;
    bool reversed;  // dismantled_by: the target dismantles the scope
    int token;
};

// The CB lists, filled while cb_types.txt loads. Function-local statics: TGL_PluginInit runs under the
// loader lock, where a file-scope std::vector / std::map constructor would run (docs/CODING.md, 1); these
// are first built from the on_keyword hook, on the game thread.
using CbList = std::vector<uintptr_t>;

using CbPercent = std::map<uintptr_t, int>;

struct Vec {
    uintptr_t begin, end, capacity;
};

// The problem functions return the localisation key of the reason (one of kTextKeys), or nullptr when
// there is none. They run on the lockstep path (slot_execute, ai_chance, the AI dismantler), so the
// answer is never a text: text() localises a key for the editor and the log only.
using Problem = const char*;

// The AI's view of the treaty as `self`, in war-score points x 100 (>= 0 accepts). Reads synced state only.
//   gain     = terms it receives (x core_gain% when the province is its core) + money it receives
//   give     = (terms it gives (x core_give% for its cores) + money it pays) x give_weight%
//   relation = relation / max x relation; when the proposer is at least coerce_ratio% as strong and the
//              relation is bad, the bad relation counts for the proposer instead (x hostile%)
//   power    = (proposer strength / its strength - 1, at most power_cap%) x power, x neighbour% if they
//   border score    = gain - give + relation + power - reluctance
struct Score {
    int64_t gain = 0, give = 0, relation = 0, power = 0, total = 0;
};

template <class T>
T fn(uint32_t va) {
    return reinterpret_cast<T>(hooks::exe_va(va));
}

inline Config g_config;
inline int g_action_token = 0;  // treaty_action
inline int g_money_token = 0;   // se_treaty_money

inline DismantleEffect g_dismantle_effects[] = {
    {"dismantle", false, false, 0},
    {"dismantle_gw", true, false, 0},
    {"dismantled_by", false, true, 0},
    {"dismantled_by_gw", true, true, 0},
};

inline int g_budget_token = 0;           // se_treaty_budget
inline uintptr_t g_prev_load = 0;       // what the CBManager_Load call called before us
inline uintptr_t g_prev_on_keyword = 0;  // CCasusBelliType slot 4 before us
inline uintptr_t g_create_trampoline = 0;
inline uintptr_t g_ai_back = 0;  // kAiTypeSwitch + 7
inline uintptr_t g_ai_done = 0;
inline uintptr_t g_vtable = 0;                      // &g_vtable_storage[1]

inline CbList& g_cbs() {
    static CbList v;
    return v;
}  // is_treaty_cb CBs, in cb_types.txt order
inline CbList& g_free_cbs() { static CbList v; return v; }              // dismantle_free CBs
inline CbList& g_infamy_cbs() { static CbList v; return v; }            // dismantle_infamy CBs
inline CbList& g_dismantling_cbs() { static CbList v; return v; }       // is_dismantling_cb CBs
inline CbList& g_to_third_cbs() { static CbList v; return v; }          // goes_to_third CBs
inline CbList& g_partition_cbs() { static CbList v; return v; }         // po_partition CBs
inline CbList& g_transfer_puppet_cbs() {
    static CbList v;
    return v;
}  // the giver's chosen puppet becomes the gainer's
inline CbPercent& g_cost_percent() { static CbPercent v; return v; }    // dismantle_cost of a CB, in percent
inline CbPercent& g_repeat_percent() { static CbPercent v; return v; }  // repeat_cost of a CB, in percent
inline CbPercent& g_ai_weight_percent() {
    static CbPercent v;
    return v;
}  // ai_dismantle_weight of a CB, in percent

// helpers.cpp
void make_game_string(uintptr_t out, const std::string& text);
std::string take_game_string(uintptr_t at);
bool is_treaty_cb(uintptr_t cb);
uintptr_t relation(int a, int b);
bool exists(int country);
bool is_human(int country);
std::string text(const char* key);
std::string replace(std::string s, const std::string& token, const std::string& value);
std::string pounds(int64_t fixed);
Vec vec(uintptr_t at);
size_t goal_count(uintptr_t action);
uintptr_t goal(uintptr_t action, size_t i);
bool selected(uintptr_t action, size_t i);
void set_vector(uintptr_t at, const void* data, size_t count, size_t size);
bool transfers_puppet(uintptr_t cb);
bool goes_to_third(uintptr_t cb);

// lists.cpp
bool is_partition_cb(uintptr_t cb);
bool province_of_interest(uint32_t province, int country);
bool of_interest(const std::vector<uintptr_t>& states, int country);
bool partition_allows(int gains, int gives, int third);
bool state_in_partition(uint32_t province, int third);
void add_partition_cores(uintptr_t g);

// goals.cpp
uintptr_t puppet_goal(uintptr_t g, uint8_t (&buffer)[kWarGoalSize]);
int peace_cost(uintptr_t goal_ptr);
int infamy(uintptr_t goal_ptr);
bool has_peace_option(uintptr_t cb, int token);
void build_goal(void* out, const treaty::Term& term);
std::vector<uintptr_t> target_states(uintptr_t goal_ptr);
bool scoped_allowed_country(uintptr_t cb, int gains, int gives, int third);
void log_conditions_impl(uintptr_t cb, int gains, int gives, int third);
bool goal_valid_scoped(uintptr_t g);

// rules.cpp
Problem term_problem(uintptr_t action, uintptr_t g);
int budget_of(uintptr_t action);
bool is_forced(uintptr_t action);
bool is_notice(uintptr_t action);
bool is_dismantling_cb(uintptr_t cb);
bool is_free_cb(uintptr_t cb);
bool charges_infamy(uintptr_t cb);
int dismantle_points(uintptr_t g);
int forced_term_infamy(uintptr_t action);
int repeat_percent(uintptr_t action, size_t i);
int term_points_at(uintptr_t action, size_t i, bool forced);
int forced_points(uintptr_t action);
int overflow_infamy(int over);
Problem treaty_problem(uintptr_t action);

// score.cpp
bool is_core_of(uint32_t province_id, int country);
Score score_details(uintptr_t action, int self);
int score_for(uintptr_t action, int self);
bool yesmen();

// action.cpp
uintptr_t new_treaty();
uintptr_t __fastcall slot_clone(uintptr_t self, void*);
void __fastcall slot_execute(uintptr_t self, void*, void*);
void ai_thunk();  // naked: jumped to from kAiTypeSwitch
uintptr_t __cdecl create_by_type(int token);
void build_vtable();

// keywords.cpp
void __stdcall load_cbs(uintptr_t manager, uintptr_t block);
void __fastcall on_keyword(uintptr_t cb, void*, uintptr_t parser, int token);

// dismantle.cpp
bool is_great_power(int country);
bool allied(int a, int b);
bool is_secondary_power(int country);
void delete_treaty(uintptr_t action);
std::vector<uintptr_t> states_moved(const treaty::Term& term);
int ai_weight(uintptr_t cb);
void add_pending(int country, uintptr_t action);
std::string tag_name(int index);
void install_dismantle();

}  // namespace se::features::treaty_impl
