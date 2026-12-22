#include "features/treaty/internal.h"

#include <vector>

#include "game/map.h"
#include "log.h"

// War goals as treaty terms: building them, and asking the engine for cost, infamy and validity.

namespace se::features::treaty_impl {

namespace {

// Lexer, CB loading, CBs
constexpr uint32_t kCbHasPeaceOption = 0x0090A800;  // EAX = cb, ECX = token -> AL

constexpr uint32_t kWarGoalTargetStates = 0x0094E4D0;   // ECX = out vector<CState*>, stdcall (goal)
constexpr uint32_t kCbAllowedStates = 0xA0;  // CAndTrigger
constexpr uint32_t kCbAllowedCountries = 0xD8;  // CAndTrigger
constexpr uint32_t kWarGoalCtor = 0x0094BDB0;   // EAX = this, ECX = cb, (actorTag, actorIdx, recTag, recIdx)
constexpr uint32_t kWarGoalPeaceCost = 0x00951920;  // stdcall (goal, int* out, bool)
constexpr uint32_t kWarGoalInfamy = 0x009500E0;     // EDI = int* out, stdcall (goal)
constexpr uint32_t kWarGoalIsValid = 0x00952850;    // thiscall ECX = goal, (war, crisis, 0) -> AL
constexpr uint32_t kGoalThirdTag = 0x10;

bool goal_valid(uintptr_t goal_ptr) {
    using ValidFn = bool(__fastcall*)(uintptr_t, void*, uintptr_t, bool, int);
    return fn<ValidFn>(kWarGoalIsValid)(goal_ptr, nullptr, 0, false, 0);
}

bool scoped_allowed_state(uintptr_t cb, int gains, int third, uint32_t province) {
    // As WarGoal_GetTargetStates: a province scope (+0x18) for the state's first province, THIS = the
    // gaining country, FROM = the third country in the evaluated scope.
    alignas(8) uint8_t scope[game::kEventScopeSize];
    alignas(8) uint8_t this_scope[game::kEventScopeSize];
    using ScopeCtorFn = void(__fastcall*)(void*, void*, void*);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(scope, nullptr, nullptr);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(this_scope, nullptr, nullptr);
    *reinterpret_cast<uint32_t*>(this_scope + game::kScopeCountryTag) =
        read<uint32_t>(game::country(gains) + game::kCountryTag);
    *reinterpret_cast<int*>(this_scope + game::kScopeCountryIndex) = gains;
    *reinterpret_cast<void**>(scope + game::kScopeThis) = this_scope;
    *reinterpret_cast<uint32_t*>(scope + game::kScopeStateProvince) = province;
    for (uint8_t* sc : {scope, this_scope}) {
        *reinterpret_cast<uint32_t*>(sc + game::kScopeFromTag) =
            read<uint32_t>(game::country(third) + game::kCountryTag);
        *reinterpret_cast<int*>(sc + game::kScopeFromIndex) = third;
    }
    uintptr_t trigger = cb + kCbAllowedStates;
    using EvalFn = bool(__fastcall*)(uintptr_t, void*, void*);
    return read<EvalFn>(read<uintptr_t>(trigger) + game::kTriggerEvaluate)(trigger, nullptr, scope);
}

}  // namespace

// The goal a term with a third country amounts to; it is priced, infamy counted and executed as that one.
// po_transfer_puppet: the po_make_puppet goal of the gainer over the third country. goes_to_third: the same
// CB and place, with the third country (an ally) as the one who gains. Else the term itself.
uintptr_t puppet_goal(uintptr_t g, uint8_t (&buffer)[kWarGoalSize]) {
    uintptr_t cb = read<uintptr_t>(g + kGoalCb);
    int third = read<int>(g + kGoalThirdIndex);
    if (!third) {
        return g;
    }
    if (transfers_puppet(cb)) {
        build_goal(buffer, {cb, read<int>(g + kGoalActorIndex), third, 0, 0});
        return reinterpret_cast<uintptr_t>(buffer);
    }
    if (goes_to_third(cb)) {
        build_goal(buffer,
                   {cb, third, read<int>(g + kGoalReceiverIndex), read<uint32_t>(g + kGoalProvince), 0});
        return reinterpret_cast<uintptr_t>(buffer);
    }
    return g;
}

int peace_cost(uintptr_t goal_ptr) {
    uint8_t buffer[kWarGoalSize];
    goal_ptr = puppet_goal(goal_ptr, buffer);
    int out = 0;
    using CostFn = int*(__stdcall*)(uintptr_t, int*, bool);
    fn<CostFn>(kWarGoalPeaceCost)(goal_ptr, &out, false);
    return out;
}

int infamy(uintptr_t goal_ptr) {
    uint8_t buffer[kWarGoalSize];
    goal_ptr = puppet_goal(goal_ptr, buffer);
    int out = 0;
    int* out_ptr = &out;
    uintptr_t f = hooks::exe_va(kWarGoalInfamy);
    __asm {
        push edi
        mov edi, out_ptr
        push goal_ptr
        call f
        pop edi
    }
    return out;
}

bool has_peace_option(uintptr_t cb, int token) {
    uintptr_t f = hooks::exe_va(kCbHasPeaceOption);
    bool result;
    __asm {
        mov eax, cb
        mov ecx, token
        call f
        mov result, al
    }
    return result;
}

// Builds a CWarGoal in `out` (0x40 bytes).
void build_goal(void* out, const treaty::Term& term) {
    uintptr_t actor = game::country(term.actor);
    uintptr_t receiver = game::country(term.receiver);
    uint32_t actor_tag = read<uint32_t>(actor + game::kCountryTag);
    uint32_t receiver_tag = read<uint32_t>(receiver + game::kCountryTag);
    int actor_index = term.actor;
    int receiver_index = term.receiver;
    uintptr_t cb = term.cb;
    void* goal_memory = out;
    uintptr_t f = hooks::exe_va(kWarGoalCtor);
    __asm {
        push receiver_index
        push receiver_tag
        push actor_index
        push actor_tag
        mov eax, goal_memory
        mov ecx, cb
        call f
    }
    *reinterpret_cast<uint32_t*>(reinterpret_cast<uintptr_t>(out) + kGoalProvince) = term.province;
    if (term.third) {
        *reinterpret_cast<uint32_t*>(reinterpret_cast<uintptr_t>(out) + kGoalThirdTag) =
            read<uint32_t>(game::country(term.third) + game::kCountryTag);
        *reinterpret_cast<int*>(reinterpret_cast<uintptr_t>(out) + kGoalThirdIndex) = term.third;
    }
}

// The states a goal takes (WarGoal_GetTargetStates), for the moving options' last-state guard.
std::vector<uintptr_t> target_states(uintptr_t goal_ptr) {
    uintptr_t vec[3] = {0, 0, 0};
    uintptr_t* states_out = vec;
    uintptr_t f = hooks::exe_va(kWarGoalTargetStates);
    __asm {
        mov ecx, states_out
        push goal_ptr
        call f
    }
    std::vector<uintptr_t> states;
    for (uintptr_t p = vec[0]; p < vec[1]; p += 4) {
        states.push_back(read<uintptr_t>(p));
    }
    if (vec[0]) {
        game_delete(reinterpret_cast<void*>(vec[0]));
    }
    return states;
}

bool scoped_allowed_country(uintptr_t cb, int gains, int gives, int third) {
    if (is_partition_cb(cb) && !partition_allows(gains, gives, third)) {
        return false;  // a partition's country, with land held by the giver (then allowed_countries too)
    }
    alignas(8) uint8_t scope[game::kEventScopeSize];
    alignas(8) uint8_t this_scope[game::kEventScopeSize];
    using ScopeCtorFn = void(__fastcall*)(void*, void*, void*);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(scope, nullptr, nullptr);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(this_scope, nullptr, nullptr);
    auto set_country = [](uint8_t* s, int index) {
        *reinterpret_cast<uint32_t*>(s + game::kScopeCountryTag) =
            read<uint32_t>(game::country(index) + game::kCountryTag);
        *reinterpret_cast<int*>(s + game::kScopeCountryIndex) = index;
    };
    set_country(scope, gives);
    set_country(this_scope, gains);
    *reinterpret_cast<void**>(scope + game::kScopeThis) = this_scope;
    // The candidate as FROM: in the THIS scope, where conditions on the scope find it (as WarGoal_IsValid
    // puts it), and in the scope itself, which nested scopes copy (EventScope_Copy): any_owned_province =
    // { is_core = FROM } reads it there.
    for (uint8_t* s : {scope, this_scope}) {
        *reinterpret_cast<uint32_t*>(s + game::kScopeFromTag) =
            read<uint32_t>(game::country(third) + game::kCountryTag);
        *reinterpret_cast<int*>(s + game::kScopeFromIndex) = third;
    }
    uintptr_t trigger = cb + kCbAllowedCountries;
    using EvalFn = bool(__fastcall*)(uintptr_t, void*, void*);
    return read<EvalFn>(read<uintptr_t>(trigger) + game::kTriggerEvaluate)(trigger, nullptr, scope);
}

void log_conditions_impl(uintptr_t cb, int gains, int gives, int third) {
    alignas(8) uint8_t scope[game::kEventScopeSize];
    alignas(8) uint8_t this_scope[game::kEventScopeSize];
    using ScopeCtorFn = void(__fastcall*)(void*, void*, void*);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(scope, nullptr, nullptr);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(this_scope, nullptr, nullptr);
    auto set_country = [](uint8_t* s, int index) {
        *reinterpret_cast<uint32_t*>(s + game::kScopeCountryTag) =
            read<uint32_t>(game::country(index) + game::kCountryTag);
        *reinterpret_cast<int*>(s + game::kScopeCountryIndex) = index;
    };
    set_country(scope, gives);
    set_country(this_scope, gains);
    *reinterpret_cast<void**>(scope + game::kScopeThis) = this_scope;
    for (uint8_t* s : {scope, this_scope}) {
        *reinterpret_cast<uint32_t*>(s + game::kScopeFromTag) =
            read<uint32_t>(game::country(third) + game::kCountryTag);
        *reinterpret_cast<int*>(s + game::kScopeFromIndex) = third;
    }
    uintptr_t begin = read<uintptr_t>(cb + kCbAllowedCountriesChildren);
    uintptr_t end = read<uintptr_t>(cb + kCbAllowedCountriesChildren + 4);
    using EvalFn = bool(__fastcall*)(uintptr_t, void*, void*);
    for (uintptr_t p = begin; p < end; p += 4) {
        uintptr_t child = read<uintptr_t>(p);
        bool ok = read<EvalFn>(read<uintptr_t>(child) + game::kTriggerEvaluate)(child, nullptr, scope);
        uint32_t vtable =
            static_cast<uint32_t>(read<uintptr_t>(child) - hooks::exe_base() + hooks::kListingBase);
        logf("treaty:     condition %u (vtable %08X): %s", static_cast<unsigned>((p - begin) / 4), vtable,
             ok ? "yes" : "no");
    }
}

// The war goal's validity. Without a third country, WarGoal_IsValid. With one (allowed_countries), as the
// peace's execution scopes it: WarGoal_IsValid keeps FROM in the THIS scope only, so nested conditions
// (any_owned_province = { is_core = FROM }) never see it and it refuses every liberation; the game's own
// WarGoal_GetTargetStates puts FROM in the evaluated scope, and that is what the execution uses.
bool goal_valid_scoped(uintptr_t g) {
    int third = read<int>(g + kGoalThirdIndex);
    if (!third) {
        return goal_valid(g);
    }
    uintptr_t cb = read<uintptr_t>(g + kGoalCb);
    int gains = read<int>(g + kGoalActorIndex);
    int gives = read<int>(g + kGoalReceiverIndex);
    if (!exists(gives) || !scoped_allowed_country(cb, gains, gives, third)) {
        return false;
    }
    if (is_partition_cb(cb) && !state_in_partition(read<uint32_t>(g + kGoalProvince), third)) {
        return false;  // the state holds none of the partition's land
    }
    if (read<uintptr_t>(cb + kCbAllowedStatesChildren + 4) ==
        read<uintptr_t>(cb + kCbAllowedStatesChildren)) {
        return true;
    }
    // all_allowed_states: the game's WarGoal_GetTargetStates (already filtered by allowed_states);
    // otherwise the state of the chosen province.
    std::vector<uintptr_t> states;
    if (read<uint8_t>(cb + kCbAllAllowedStates)) {
        states = target_states(g);
    } else if (uint32_t id = read<uint32_t>(g + kGoalProvince)) {
        states.push_back(read<uintptr_t>(game::province(id) + game::kProvinceState));
    }
    if (states.empty()) {
        logf("treaty:   goal check, third %d: no target states (all_allowed_states %d)", third,
             read<uint8_t>(cb + kCbAllAllowedStates));
        return false;
    }
    for (uintptr_t st : states) {
        uintptr_t ids = st + game::kStateProvinceIds;
        if (read<uintptr_t>(ids) == read<uintptr_t>(ids + 4) ||
            read<int>(st + game::kStateOwnerIndex) != gives) {
            logf("treaty:   goal check, third %d: one of %u states has %d provinces, owner %d (giver %d)",
                 third, static_cast<unsigned>(states.size()),
                 static_cast<int>((read<uintptr_t>(ids + 4) - read<uintptr_t>(ids)) / 4),
                 read<int>(st + game::kStateOwnerIndex), gives);
            return false;
        }
        if (!read<uint8_t>(cb + kCbAllAllowedStates) &&
            !scoped_allowed_state(cb, gains, third, read<uint32_t>(read<uintptr_t>(ids)))) {
            return false;
        }
    }
    return true;
}

}  // namespace se::features::treaty_impl
