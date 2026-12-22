#include "features/treaty/internal.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#include "features/treaty_ui.h"
#include "game/localisation.h"
#include "hooks/thunk.h"
#include "log.h"

// CTreatyAction: the vtable copied from CPeaceAction and the slots replaced in it, the factory hook and the
// AI's answer to a pending treaty.

namespace se::features::treaty_impl {

namespace {

// DiplomaticAction_ShowIncoming: thiscall (owner), DefaultDialog
constexpr uint32_t kShowIncoming = 0x00913020;
constexpr uint32_t kPeaceVtable = 0x00E34474;
constexpr uint32_t kBaseActionVtable = 0x00E3405C;
constexpr uint32_t kPeaceCtorDefault = 0x00916A30; // stdcall (this, date, actorTag, actorIdx, recTag, recIdx)
constexpr uint32_t kPeaceCopyCtor = 0x00916B50;     // stdcall (this, src)
constexpr uint32_t kPeaceWriteFields = 0x00919660;  // thiscall (stream)
constexpr uint32_t kPeaceOnKeyword = 0x00919690;    // thiscall (parser, token)
constexpr uint32_t kNullDate = 0x01259ABC;
constexpr uint32_t kActionSize = 0xA8;
constexpr uint32_t kWarGoalExecute = 0x0094E660;  // stdcall (goal)
constexpr uint32_t kVassalRelease = 0x0094FF30;   // (CountryRef* vassal, CountryRef* overlord)
constexpr uint32_t kValidateCapital = 0x0050E540;      // stdcall (country)
constexpr uint32_t kRepositionArmies = 0x005B53D0;     // stdcall (world+0xAB4, country)
constexpr uint32_t kUpdatePortBlockade = 0x004B7C50;   // EDI = province
constexpr uint32_t kUpdateHostileFlags = 0x005DBD90;   // EAX = unit list
constexpr uint32_t kCalculateDistribution = 0x00520150;  // stdcall (country)
constexpr uint32_t kAiDailyUpdate = 0x0085CCB0;        // EAX = country + 0x364

// Game memory (game::game_new / game_delete) and strings
constexpr uint32_t kWriteToken = 0x009A0940;      // ECX = token, stdcall (stream)

constexpr uint32_t kWriteString = 0x0099F770;     // thiscall ECX = std::string*, (stream, 0)
constexpr uint32_t kTermsText = 0x00929480;       // thiscall ECX = offer, (std::string* out)

uintptr_t g_vtable_storage[kSlotCount + 1];  // [0] = RTTI locator, then the slots

int __fastcall slot_type_id(uintptr_t, void*) { return g_action_token; }

uintptr_t __fastcall slot_name(uintptr_t, void*, uintptr_t out) {
    make_game_string(out, "SE_TREATY");
    return out;
}

uintptr_t __fastcall slot_title(uintptr_t, void*, uintptr_t out) {
    make_game_string(out, text("SE_TREATY_TITLE"));
    return out;
}

// The recipient's box: the terms, one bullet each (the peace offer's text), and the money.
uintptr_t __fastcall slot_offer_text(uintptr_t self, void*, uintptr_t out) {
    std::string body = text("SE_TREATY_OFFER");
    uint8_t terms[0x1C];
    using TermsFn = void(__fastcall*)(uintptr_t, void*, void*);
    fn<TermsFn>(kTermsText)(self + 0x28, nullptr, terms);
    body += "\n" + take_game_string(reinterpret_cast<uintptr_t>(terms));
    int64_t m = read<int64_t>(self + kMoney);
    if (m != 0) {
        body += "\n" + replace(text(m > 0 ? "SE_TREATY_MONEY_ACTOR" : "SE_TREATY_MONEY_RECIPIENT"), "$MONEY$",
                               pounds(m > 0 ? m : -m));
    }
    make_game_string(out, body);
    return out;
}

// A notice holds terms already applied: nothing to check, it is only shown.
bool __fastcall slot_can_perform(uintptr_t self, void*, bool) {
    return is_notice(self) || !treaty_problem(self);
}

// A forced treaty needs no consent and no diplomat on the road.
bool __fastcall slot_auto_accept(uintptr_t self, void*) { return is_forced(self); }

bool __fastcall slot_travels(uintptr_t self, void*) { return !is_forced(self); }

// A pending action of the local player, shown once: a forced treaty in its pending list is the winner's
// turn to dismantle a loser, a notice the terms an AI imposed on it (both the editor); any other, the
// DefaultDialog box for the recipient.
void __fastcall slot_show_incoming(uintptr_t self, void*, uintptr_t owner) {
    if (is_forced(self) || is_notice(self)) {
        treaty_ui::show_forced(owner, self);
        return;
    }
    fn<void(__fastcall*)(uintptr_t, void*, uintptr_t)>(kShowIncoming)(self, nullptr, owner);
}

// Vassal_Release(&vassal, &overlord) as po_release_puppet calls it; ESP is restored here, so the
// convention does not matter.
void release_vassal(int vassal, int overlord) {
    uint32_t vassal_ref[2] = {read<uint32_t>(game::country(vassal) + game::kCountryTag),
                              static_cast<uint32_t>(vassal)};
    uint32_t overlord_ref[2] = {read<uint32_t>(game::country(overlord) + game::kCountryTag),
                                static_cast<uint32_t>(overlord)};
    uint32_t* v = vassal_ref;
    uint32_t* o = overlord_ref;
    uintptr_t f = hooks::exe_va(kVassalRelease);
    __asm {
        mov esi, esp
        push o
        push v
        call f
        mov esp, esi
    }
}

// The answer and CB texts go into the game's table when the CBs load (load_cbs) and when the GUI loads;
// the sim-side slots below make sure of it once more, the first time only (ensure_message_texts looks
// every key up and scans the localisation files for missing ones: not on every lockstep call).
void ensure_texts_once() {
    static bool done = false;
    if (!done) {
        done = true;
        treaty_ui::ensure_message_texts();
    }
}

void __fastcall slot_on_decline(uintptr_t, void*, void*) { ensure_texts_once(); }

// `token = value` in a save or command stream.
void write_number(uintptr_t stream, int token, int64_t number) {
    uintptr_t write_token = hooks::exe_va(kWriteToken);
    __asm {
        push stream
        mov ecx, token
        call write_token
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(number));
    std::string value = buf;
    GameString game_value(value);
    using StringFn = void(__fastcall*)(const GameString*, void*, uintptr_t, int);
    fn<StringFn>(kWriteString)(&game_value, nullptr, stream, 0);
}

void __fastcall slot_write_fields(uintptr_t self, void*, uintptr_t stream) {
    using WriteFn = void(__fastcall*)(uintptr_t, void*, uintptr_t);
    fn<WriteFn>(kPeaceWriteFields)(self, nullptr, stream);
    if (int64_t m = read<int64_t>(self + kMoney)) {
        write_number(stream, g_money_token, m);
    }
    if (int budget = read<int>(self + kBudget); budget && g_budget_token) {
        write_number(stream, g_budget_token, budget);
    }
}

void __fastcall slot_on_keyword(uintptr_t self, void*, uintptr_t parser, int token) {
    if (g_money_token && token == g_money_token) {
        const char* value = reinterpret_cast<const char*>(parser + game::kParserValueText);
        *reinterpret_cast<int64_t*>(self + kMoney) = std::strtoll(value, nullptr, 10);
        return;
    }
    if (g_budget_token && token == g_budget_token) {
        const char* value = reinterpret_cast<const char*>(parser + game::kParserValueText);
        *reinterpret_cast<int*>(self + kBudget) = static_cast<int>(std::strtol(value, nullptr, 10));
        return;
    }
    using KeyFn = void(__fastcall*)(uintptr_t, void*, uintptr_t, int);
    fn<KeyFn>(kPeaceOnKeyword)(self, nullptr, parser, token);
}

// The chance AI_ProcessPendingProposals rolls against (0 or 100).
int __stdcall ai_chance(uintptr_t action) {
    ensure_texts_once();
    int r = read<int>(action + kRecipientIndex);
    int a = read<int>(action + kActorIndex);
    if (Problem why = treaty_problem(action)) {
        logf("treaty: AI %d refuses %d: %s", r, a, why);
        return 0;
    }
    Score s = score_details(action, r);
    bool accept = s.total >= 0 || yesmen();
    logf("treaty: AI %d %s %d: gain %lld - give %lld + relation %lld + power %lld - reluctance %d = %lld%s",
         r, accept ? "accepts" : "refuses", a, s.gain, s.give, s.relation, s.power,
         g_config.treaty_ai_reluctance * 100, s.total, yesmen() ? " (yesmen)" : "");
    return accept ? 100 : 0;
}

}  // namespace

// --- CTreatyAction slots -------------------------------------------------------------------------

uintptr_t new_treaty() {
    void* memory = game_new(kActionSize);
    if (!memory) {
        return 0;
    }
    using CtorFn = uintptr_t(__stdcall*)(void*, uint32_t, uint32_t, int, uint32_t, int);
    fn<CtorFn>(kPeaceCtorDefault)(memory, read<uint32_t>(hooks::exe_va(kNullDate)), 0x2D2D2D, 0, 0x2D2D2D, 0);
    auto action = reinterpret_cast<uintptr_t>(memory);
    *reinterpret_cast<uintptr_t*>(action) = g_vtable;
    *reinterpret_cast<int64_t*>(action + kMoney) = 0;
    *reinterpret_cast<int*>(action + kBudget) = 0;
    return action;
}

uintptr_t __fastcall slot_clone(uintptr_t self, void*) {
    void* memory = game_new(kActionSize);
    if (!memory) {
        return 0;
    }
    using CopyFn = uintptr_t(__stdcall*)(void*, uintptr_t);
    fn<CopyFn>(kPeaceCopyCtor)(memory, self);
    auto copy = reinterpret_cast<uintptr_t>(memory);
    *reinterpret_cast<uintptr_t*>(copy) = g_vtable;
    *reinterpret_cast<int64_t*>(copy + kMoney) = read<int64_t>(self + kMoney);
    *reinterpret_cast<int*>(copy + kBudget) = read<int>(self + kBudget);
    return copy;
}

void __fastcall slot_execute(uintptr_t self, void*, void*) {
    ensure_texts_once();
    int a = read<int>(self + kActorIndex);
    int r = read<int>(self + kRecipientIndex);
    if (is_notice(self)) {
        return;  // its terms were applied when the AI imposed them
    }
    if (Problem why = treaty_problem(self)) {
        logf("treaty: %d -> %d accepted but not applied: %s", a, r, why);
        return;
    }
    // A forced treaty costs infamy only for the points past its budget.
    bool forced = is_forced(self);
    if (forced) {
        int over = forced_points(self) - budget_of(self);
        if (over > 0) {
            int added = overflow_infamy(over);
            *reinterpret_cast<int*>(game::country(a) + game::kCountryInfamy) += added;
            logf("treaty: %d imposes %d points past its budget of %d on %d: +%d.%03d infamy", a, over,
                 budget_of(self), r, added / 1000, added % 1000);
        }
        if (int terms_infamy = forced_term_infamy(self)) {  // dismantle_infamy terms cost theirs anyway
            *reinterpret_cast<int*>(game::country(a) + game::kCountryInfamy) += terms_infamy;
            logf("treaty: %d takes land from %d: +%d.%03d infamy", a, r, terms_infamy / 1000,
                 terms_infamy % 1000);
        }
    }
    size_t applied = 0;
    for (size_t i = 0, n = goal_count(self); i < n; ++i) {
        if (!selected(self, i)) {
            continue;
        }
        uintptr_t g = goal(self, i);
        if (Problem term_why = term_problem(self, g)) {  // an earlier term may have changed the map
            logf("treaty: term %u skipped: %s", static_cast<unsigned>(i), term_why);
            continue;
        }
        if (g_config.treaty_infamy && !forced) {
            uintptr_t gainer = game::country(read<int>(g + kGoalActorIndex));
            *reinterpret_cast<int*>(gainer + game::kCountryInfamy) += infamy(g);
        }
        uint8_t buffer[kWarGoalSize];
        uintptr_t run = puppet_goal(g, buffer);
        if (run != g && transfers_puppet(read<uintptr_t>(g + kGoalCb))) {
            release_vassal(read<int>(g + kGoalThirdIndex), read<int>(g + kGoalReceiverIndex));
        }
        if (is_partition_cb(read<uintptr_t>(g + kGoalCb))) {
            add_partition_cores(g);
        }
        fn<void(__stdcall*)(uintptr_t)>(kWarGoalExecute)(run);
        ++applied;
    }
    int64_t m = read<int64_t>(self + kMoney);
    if (m != 0) {
        uintptr_t payer = game::country(m > 0 ? a : r);
        uintptr_t payee = game::country(m > 0 ? r : a);
        int64_t amount = m > 0 ? m : -m;
        *reinterpret_cast<int64_t*>(payer + game::kCountryTreasury) -= amount;
        *reinterpret_cast<int64_t*>(payee + game::kCountryTreasury) += amount;
    }
    // The repairs a peace runs for its participants (CPeaceAction_Execute, 0x009183F8).
    uintptr_t world = game::world();
    for (int index : {a, r}) {
        uintptr_t c = game::country(index);
        fn<void(__stdcall*)(uintptr_t)>(kValidateCapital)(c);
        if (read<uint8_t>(world + game::kWorldRunning)) {
            fn<void(__stdcall*)(uintptr_t, uintptr_t)>(kRepositionArmies)(world + game::kWorldMilitary, c);
            uintptr_t blockade = hooks::exe_va(kUpdatePortBlockade);
            for (uintptr_t node = read<uintptr_t>(c + game::kCountryControlled); node;
                 node = read<uintptr_t>(node + 8)) {
                uintptr_t province = game::province(read<uint32_t>(node));
                __asm {
                    push edi
                    mov edi, province
                    call blockade
                    pop edi
                }
            }
            uintptr_t units = c + game::kCountryArmies;
            uintptr_t hostile = hooks::exe_va(kUpdateHostileFlags);
            __asm {
                mov eax, units
                call hostile
            }
        }
        if (applied) {
            fn<void(__stdcall*)(uintptr_t)>(kCalculateDistribution)(c);
        }
        uintptr_t ai = c + game::kCountryAi;
        uintptr_t daily = hooks::exe_va(kAiDailyUpdate);
        __asm {
            mov eax, ai
            call daily
        }
    }
    logf("treaty: %d -> %d applied (%u terms, money %lld)", a, r, static_cast<unsigned>(applied),
         static_cast<long long>(m / kMoneyOne));
}

// Jumped to from kAiTypeSwitch, ESI = the pending action.
__declspec(naked) void ai_thunk() {
    __asm {
        mov eax, [esi]
        cmp eax, g_vtable
        jne vanilla
        SE_SAVE_ALL
        push esi
        call ai_chance
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        jmp g_ai_done
    vanilla:
        mov edx, [eax + 0x20]
        mov ecx, esi
        jmp g_ai_back
    }
}

uintptr_t __cdecl create_by_type(int token) {
    if (g_action_token && token == g_action_token) {
        return new_treaty();
    }
    return reinterpret_cast<uintptr_t(__cdecl*)(int)>(g_create_trampoline)(token);
}

// --- Install -------------------------------------------------------------------------------------

void build_vtable() {
    uintptr_t peace = hooks::exe_va(kPeaceVtable);
    // RTTI of the base class: a cast to CPeaceAction must not take a treaty for a peace offer.
    g_vtable_storage[0] = read<uintptr_t>(hooks::exe_va(kBaseActionVtable) - 4);
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        g_vtable_storage[i + 1] = read<uintptr_t>(peace + i * 4);
    }
    g_vtable = reinterpret_cast<uintptr_t>(&g_vtable_storage[1]);
    auto set = [](uint32_t slot, uintptr_t f) { g_vtable_storage[slot + 1] = f; };
    auto set_exe = [&](uint32_t slot, uint32_t va) { set(slot, hooks::exe_va(va)); };
    set(2, reinterpret_cast<uintptr_t>(&slot_write_fields));
    set(4, reinterpret_cast<uintptr_t>(&slot_on_keyword));
    set(7, reinterpret_cast<uintptr_t>(&slot_title));
    set(8, reinterpret_cast<uintptr_t>(&slot_type_id));
    set(9, reinterpret_cast<uintptr_t>(&slot_name));
    set(12, reinterpret_cast<uintptr_t>(&slot_clone));
    set(13, reinterpret_cast<uintptr_t>(&slot_show_incoming));  // DefaultDialog, or the dismantle editor
    set_exe(14, 0x00912E70);  // DiplomaticAction_CreateDialog (never reached: not in the view's table)
    set(16, reinterpret_cast<uintptr_t>(&slot_offer_text));
    set_exe(17, 0x00633620);  // no third parties
    set_exe(18, 0x0092C720);  // SetRecipient: the base's, no war lookup
    set_exe(19, 0x0092C700);  // SetActor
    for (uint32_t slot = 20; slot <= 23; ++slot) {
        set_exe(slot, 0x00424B40);  // no diplomatic or influence cost, no relation change
    }
    set_exe(26, 0x00A31490);  // not while at war with the recipient
    set(27, reinterpret_cast<uintptr_t>(&slot_auto_accept));  // only a forced one
    set(28, reinterpret_cast<uintptr_t>(&slot_travels));      // diplomat travel time, but for a forced one
    set(32, reinterpret_cast<uintptr_t>(&slot_execute));
    set(34, reinterpret_cast<uintptr_t>(&slot_on_decline));  // declined: nothing but the message texts
    set(36, reinterpret_cast<uintptr_t>(&slot_can_perform));
    set_exe(37, 0x00928300);  // no "cannot send" text
}

}  // namespace se::features::treaty_impl
