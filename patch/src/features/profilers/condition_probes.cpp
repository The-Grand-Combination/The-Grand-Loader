// The probes of condition_profiler.
//
// Every trigger (CTrigger and its 235 subclasses) has a vector of child conditions at +0x08/+0x0C, filled by
// TriggerBlock_AddChild (0x008B33E0, vtable slot 4: thiscall (parser, token), RET 8). A block is evaluated in
// two ways: through its Evaluate (slot 6), or by a loop inlined in the caller over the children themselves
// (pop chances: Pop_DailyChances 0x00958DF0, CAdditiveMTTH's evaluation 0x008AEC00). A hook on
// CAndTrigger_Evaluate would miss the second kind, so the probe goes into the vector: the block keeps one child,
// a CAndTrigger or COrTrigger of ours (a copy of the class's vtable with another Evaluate) that owns the
// original children. AND { a b } = AND { AND { a b } }, OR { a b } = OR { OR { a b } } and
// NOT { a b } = NOT { OR { a b } }, so every result stays as it was, and so do the tooltips but for one more
// level. The block's old vector buffer goes to the probe; the probe and the new one-entry buffer come from the
// game's heap, so the game's destructors (slot 0: 0x008B7E90) free all of it.
//
// One call in about kSampleEvery evaluates every condition and times each. Each thread counts its own calls down
// to the next sample, whatever the block, so nothing shared is written in between; the interval is random: a
// fixed one would keep meeting the same countries. A block's calls are its samples x kSampleEvery. Evaluating a condition the game would not have reached is what a
// tooltip does too (TriggerList_Tooltip), and triggers only read (docs/re/systems/parallel-triggers.md); one
// that faults because an earlier condition protects it is caught, marked and not asked again out of turn.
//
// Text: the scripts' parser (ScriptParser) holds the key at +0x20 {type, text +0x04} and the value at +0x228,
// the same, when slot 4 is called; the reader's file at [[+0x1C]+0x04]: line +0x08, name +0x14.
// TriggerBlock_AddChild is entered through those vtable slots and, from CMtthModifier_OnToken, by the CALL at
// 0x008AE2A2. The function itself is left alone: the Script Extender hooks its entry.

#include "features/profilers/condition_probes.h"

#include <windows.h>

#include <intrin.h>

#include <cstring>
#include <iterator>
#include <unordered_map>

#include "crash_log.h"
#include "game/string.h"
#include "game/triggers.h"
#include "hooks/memory.h"
#include "log.h"
#include "util/clock.h"

namespace cp::features::conditions {

namespace {

constexpr uint32_t kAddChildRva = 0x4B33E0;           // TriggerBlock_AddChild
constexpr uint32_t kModifierAddChildCallRva = 0x4AE2A2;  // in CMtthModifier_OnToken
constexpr uint32_t kAddChildSlot = 0x10;
constexpr uint32_t kRegionScopeVtableRva = 0xA305F0;  // CRegionScopeTrigger

// The triggers that evaluate their children. All but OR and NOT need every one of them true.
constexpr uint32_t kContainerVtableRvas[] = {
    game::kAndTriggerVtableRva,
    0xA2CE78,  // CMTTHModifier (slot 4 is its own: the CALL above)
    game::kOrTriggerVtableRva,
    game::kNotTriggerVtableRva,
    0xA2FBE0,  // CContextTrigger: owner, THIS, a tag...
    kRegionScopeVtableRva,
    0xA30660,  // CAnyNeighborProvinceTrigger
    0xA30698,  // CAnySubstateTrigger
    0xA306D0,  // CAnyOwnedProvinceTrigger
    0xA30708,  // CAnyStateTrigger
    0xA309E0,  // CAnyNeighborCountryTrigger
    0xA30A18,  // CWarCountriesTrigger
    0xA30A50,  // CAnySphereMemberTrigger
    0xA30A88,  // CAnyCoreTrigger
    0xA30AC0,  // CAllCoreTrigger
    0xA314D0,  // CAnyPopTrigger
    0xA32500,  // CAnyGreaterPowerTrigger
};
constexpr uint32_t kModifierVtableRva = 0xA2CE78;

// ScriptParser
constexpr uint32_t kParserReader = 0x1C;
constexpr uint32_t kParserKeyText = 0x24;
constexpr uint32_t kParserValueType = 0x228;
constexpr uint32_t kParserValueText = 0x22C;
constexpr uint32_t kReaderFile = 0x04;
constexpr uint32_t kFileLine = 0x08;
constexpr uint32_t kFileName = 0x14;
constexpr uint32_t kOpenBrace = 3;  // value type of `{`
constexpr size_t kTextMax = 96;
constexpr size_t kPathMax = 260;

constexpr uint32_t kTriggerTag = 0x18D;  // +0x04 of every trigger
constexpr size_t kVtableSlots = 13;
constexpr size_t kEvaluateIndex = game::kTriggerEvaluateSlot / 4;

constexpr size_t kMaxOutcomes = 48;          // different outcomes kept per block
constexpr uint64_t kMaxCycles = 100000000;   // a longer one was interrupted: not timed
constexpr DWORD kCxxException = 0xE06D7363;  // MSVC C++ throw

using AddChildFn = uint32_t(__fastcall*)(void* self, void* edx, uintptr_t parser, int token);

// A trigger block as the game lays it out (0x1C bytes), with what the profiler needs behind it.
struct Probe {
    uintptr_t vtable;
    uint32_t tag;
    uint32_t begin, end, capacity;
    uint32_t unused[3];
    Block* block;
};
static_assert(offsetof(Probe, block) == 0x20, "past the fields of every trigger block");

// Slot -1 is the RTTI pointer.
uintptr_t g_and_vtable[kVtableSlots + 1];
uintptr_t g_or_vtable[kVtableSlots + 1];

AddChildFn g_add_child = nullptr;
std::deque<Block> g_blocks;  // probes keep pointers into it: it only grows
std::vector<std::string> g_texts{"?"};
std::unordered_map<std::string, uint32_t> g_text_ids;
std::unordered_map<uintptr_t, Source> g_sources;  // by condition

SRWLOCK g_lock = SRWLOCK_INIT;
uint64_t g_timer_overhead = 0;
int64_t g_start_qpc = 0;
uint64_t g_start_cycles = 0;
thread_local bool t_sampling = false;
thread_local uint32_t t_random = 0;
thread_local uint32_t t_until_sample = 0;  // 0: this thread has not started

// --- text --------------------------------------------------------------------------------------------

uint32_t intern(const std::string& s) {
    auto [it, added] = g_text_ids.try_emplace(s, static_cast<uint32_t>(g_texts.size()));
    if (added) {
        g_texts.push_back(s);
    }
    return it->second;
}

std::string parser_text(uintptr_t at) {
    const char* s = reinterpret_cast<const char*>(at);
    return std::string(s, strnlen(s, kTextMax));
}

Source read_source(uintptr_t parser) {
    Source source;
    std::string label = parser_text(parser + kParserKeyText);
    if (game::read32(parser + kParserValueType) != kOpenBrace) {
        label += " = " + parser_text(parser + kParserValueText);
    }
    source.text = intern(label);
    uintptr_t file = game::read32(game::read32(parser + kParserReader) + kReaderFile);
    if (file) {
        source.file = intern(game::string_at(file + kFileName, kPathMax));
        source.line = static_cast<int32_t>(game::read32(file + kFileLine));
    }
    return source;
}

uint32_t __fastcall add_child_hook(void* self, void*, uintptr_t parser, int token) {
    uintptr_t block = reinterpret_cast<uintptr_t>(self);
    Source source = read_source(parser);  // now: reading a nested block overwrites the parser's fields
    uint32_t before =
        game::read32(block + game::kTriggerBlockEnd) - game::read32(block + game::kTriggerBlockBegin);
    uint32_t result = g_add_child(self, nullptr, parser, token);
    uint32_t end = game::read32(block + game::kTriggerBlockEnd);
    if (end - game::read32(block + game::kTriggerBlockBegin) > before) {
        g_sources[game::read32(end - 4)] = source;
    }
    return result;
}

// The class name when the text is not known: "CIsAiTrigger" out of ".?AVCIsAiTrigger@@".
Source source_of(uintptr_t condition) {
    auto it = g_sources.find(condition);
    if (it != g_sources.end()) {
        return it->second;
    }
    Source source;
    uintptr_t locator = game::read32(game::read32(condition) - 4);
    std::string name = parser_text(game::read32(locator + 0x0C) + 8);
    if (name.size() > 6) {
        source.text = intern(name.substr(4, name.find("@@") - 4));
    }
    return source;
}

// --- evaluation --------------------------------------------------------------------------------------

inline char ask(uintptr_t condition, void* scope) {
    return game::evaluate_slot(condition)(reinterpret_cast<void*>(condition), nullptr, scope);
}

inline bool decides(const Block& b, char result) { return (result != 0) == b.any; }

char evaluate_plain(const Probe& p, void* scope) {
    const Block& b = *p.block;
    for (uint32_t at = p.begin; at != p.end; at += 4) {
        if (decides(b, ask(game::read32(at), scope))) {
            return b.any ? 1 : 0;
        }
    }
    return b.any ? 0 : 1;
}

int fault_filter(DWORD code) {
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == kCxxException
               ? EXCEPTION_EXECUTE_HANDLER
               : EXCEPTION_CONTINUE_SEARCH;
}

// A condition the game would not have asked now; false when it cannot be asked.
bool ask_out_of_turn(uintptr_t condition, void* scope, char* result) {
    bool ok = true;
    set_faults_expected(true);
    __try {
        *result = ask(condition, scope);
    } __except (fault_filter(GetExceptionCode())) {
        __asm emms  // what the condition left on the x87 stack
        ok = false;
    }
    set_faults_expected(false);
    return ok;
}

struct SamplingScope {
    SamplingScope() { t_sampling = true; }
    ~SamplingScope() { t_sampling = false; }
    SamplingScope(const SamplingScope&) = delete;
    SamplingScope& operator=(const SamplingScope&) = delete;
};

struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

uint32_t next_random() {  // xorshift32, never 0
    if (t_random == 0) {
        t_random = GetCurrentThreadId() * 0x9E3779B9u | 1;
    }
    t_random ^= t_random << 13;
    t_random ^= t_random >> 17;
    t_random ^= t_random << 5;
    return t_random;
}

uint32_t next_interval() { return 1 + next_random() % (2 * kSampleEvery - 1); }  // average kSampleEvery

char evaluate_sampled(const Probe& p, void* scope) {
    Block& b = *p.block;
    const size_t count = b.conditions.size();
    uint64_t cycles[kMaxConditions];
    uint64_t decided = 0, asked = 0, faulted = 0;
    const uint64_t unsafe = b.unsafe;
    size_t first = count;
    {
        SamplingScope sampling;  // blocks nested in this one just answer meanwhile
        for (size_t i = 0; i < count; i++) {
            const uint64_t bit = uint64_t{1} << i;
            uintptr_t condition = game::read32(p.begin + static_cast<uint32_t>(i) * 4);
            char result = 0;
            uint64_t start;
            if (first == count) {
                start = __rdtsc();
                result = ask(condition, scope);
            } else {
                if (unsafe & bit) {
                    continue;
                }
                start = __rdtsc();
                if (!ask_out_of_turn(condition, scope, &result)) {
                    faulted |= bit;
                    continue;
                }
            }
            uint64_t taken = __rdtsc() - start;
            cycles[i] = taken > g_timer_overhead ? taken - g_timer_overhead : 0;
            asked |= bit;
            if (decides(b, result)) {
                decided |= bit;
                if (first == count) {
                    first = i;
                }
            }
        }
    }
    Lock lock;
    b.samples++;
    b.unsafe |= faulted;
    for (size_t i = 0; i < count; i++) {
        const uint64_t bit = uint64_t{1} << i;
        Condition& c = b.conditions[i];
        if ((asked & bit) && cycles[i] < kMaxCycles) {
            c.cycles += cycles[i];
            c.timed++;
        }
        c.decided += (decided & bit) ? 1 : 0;
    }
    if (first < count) {
        b.conditions[first].first++;
    }
    bool result = first < count ? b.any : !b.any;
    b.passed += result ? 1 : 0;
    add_outcome(b.outcomes, decided, kMaxOutcomes, next_random());
    return result ? 1 : 0;
}

// Slot 6 of the probes, on the game thread and on its workers.
char __fastcall probe_evaluate(void* self, void*, void* scope) {
    const Probe& p = *static_cast<const Probe*>(self);
    if (t_sampling) {
        return evaluate_plain(p, scope);
    }
    if (t_until_sample == 0) {
        t_until_sample = next_interval();
    }
    if (--t_until_sample != 0) {
        return evaluate_plain(p, scope);
    }
    t_until_sample = next_interval();
    return evaluate_sampled(p, scope);
}

// --- wrapping ----------------------------------------------------------------------------------------

bool is_container(uint32_t vtable_rva) {
    for (uint32_t known : kContainerVtableRvas) {
        if (vtable_rva == known) {
            return true;
        }
    }
    return false;
}

bool is_probe_vtable(uintptr_t vtable) {
    return vtable == reinterpret_cast<uintptr_t>(&g_and_vtable[1]) ||
           vtable == reinterpret_cast<uintptr_t>(&g_or_vtable[1]);
}

Block& add_block(Kind kind, bool any, uint32_t owner, uint32_t part, const Block* parent, uint32_t begin,
                 size_t count) {
    Block& b = g_blocks.emplace_back();
    b.kind = kind;
    b.any = any;
    b.owner = owner;
    b.part = part;
    b.parent = parent;
    b.conditions.reserve(count);
    for (size_t i = 0; i < count; i++) {
        b.conditions.push_back({source_of(game::read32(begin + static_cast<uint32_t>(i) * 4))});
    }
    return b;
}

void put_probe(uintptr_t trigger, Block& block) {
    auto* probe = static_cast<Probe*>(game::allocate(sizeof(Probe)));
    auto* vector = static_cast<uint32_t*>(game::allocate(sizeof(uint32_t)));
    auto* fields = reinterpret_cast<uint32_t*>(trigger + game::kTriggerBlockBegin);
    *probe = {};
    probe->vtable = reinterpret_cast<uintptr_t>(block.any ? &g_or_vtable[1] : &g_and_vtable[1]);
    probe->tag = kTriggerTag;
    probe->begin = fields[0];
    probe->end = fields[1];
    probe->capacity = fields[2];
    probe->block = &block;
    *vector = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(probe));
    fields[0] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(vector));
    fields[1] = fields[0] + sizeof(uint32_t);
    fields[2] = fields[1];
}

void wrap_block(uintptr_t trigger, Kind kind, uint32_t owner, uint32_t part, const Block* parent,
                WrapCount& count) {
    uint32_t vtable = static_cast<uint32_t>(game::read32(trigger) - hooks::exe_base());
    if (vtable == kRegionScopeVtableRva) {
        count.regions++;  // fast_region_scopes reads what is inside: a probe there would turn it off
        return;
    }
    uint32_t begin = game::read32(trigger + game::kTriggerBlockBegin);
    uint32_t end = game::read32(trigger + game::kTriggerBlockEnd);
    size_t size = (end - begin) / 4;
    if (size == 0 || is_probe_vtable(game::read32(game::read32(begin)))) {
        return;
    }
    const Block* nested_in = parent;
    if (size > kMaxConditions) {
        count.too_large++;
    } else if (size > 1) {
        bool any = vtable == game::kOrTriggerVtableRva || vtable == game::kNotTriggerVtableRva;
        Block& block = add_block(kind, any, owner, part, parent, begin, size);
        put_probe(trigger, block);
        count.probes++;
        nested_in = &block;
    }
    for (uint32_t at = begin; at != end; at += 4) {
        uintptr_t child = game::read32(at);
        if (is_container(static_cast<uint32_t>(game::read32(child) - hooks::exe_base()))) {
            uint32_t name = intern(g_texts[part] + " > " + g_texts[source_of(child).text]);
            wrap_block(child, kind, owner, name, nested_in, count);
        }
    }
}

void copy_vtable(uint32_t rva, uintptr_t* out) {
    std::memcpy(out, reinterpret_cast<const void*>(hooks::exe_addr(rva) - 4),
                (kVtableSlots + 1) * sizeof(uintptr_t));
    out[1 + kEvaluateIndex] = reinterpret_cast<uintptr_t>(&probe_evaluate);
}

uint64_t measure_timer_overhead() {
    uint64_t least = ~uint64_t{0};
    for (int i = 0; i < 1000; i++) {
        uint64_t start = __rdtsc();
        uint64_t taken = __rdtsc() - start;
        least = taken < least ? taken : least;
    }
    return least;
}

}  // namespace

bool install_text_capture() {
    g_add_child = reinterpret_cast<AddChildFn>(hooks::exe_addr(kAddChildRva));
    uintptr_t original = hooks::exe_addr(kAddChildRva);
    uintptr_t hook = reinterpret_cast<uintptr_t>(&add_child_hook);
    if (hooks::call_target(hooks::exe_addr(kModifierAddChildCallRva)) != original) {
        return false;
    }
    for (uint32_t vtable : kContainerVtableRvas) {
        if (vtable != kModifierVtableRva && game::read32(hooks::exe_addr(vtable) + kAddChildSlot) != original) {
            return false;
        }
    }
    bool ok = hooks::redirect_call(hooks::exe_addr(kModifierAddChildCallRva), original, hook);
    for (uint32_t vtable : kContainerVtableRvas) {
        if (vtable != kModifierVtableRva) {
            ok = hooks::replace_pointer(hooks::exe_addr(vtable) + kAddChildSlot, original, hook) && ok;
        }
    }
    return ok;
}

bool install_probes() {
    uintptr_t evaluate_and =
        game::read32(hooks::exe_addr(game::kAndTriggerVtableRva) + game::kTriggerEvaluateSlot);
    uintptr_t evaluate_or =
        game::read32(hooks::exe_addr(game::kOrTriggerVtableRva) + game::kTriggerEvaluateSlot);
    if (!hooks::expect_bytes(evaluate_and, "\x55\x8B\xEC\x53\x56\x8B\xD9", 7) ||
        !hooks::expect_bytes(evaluate_or, "\x55\x8B\xEC\x53\x56\x57\x8B\xD9", 8)) {
        return false;
    }
    copy_vtable(game::kAndTriggerVtableRva, g_and_vtable);
    copy_vtable(game::kOrTriggerVtableRva, g_or_vtable);
    g_timer_overhead = measure_timer_overhead();
    g_start_qpc = util::qpc();
    g_start_cycles = __rdtsc();
    return true;
}

void wrap(uintptr_t trigger, Kind kind, const std::string& owner, const std::string& part, WrapCount& count) {
    wrap_block(trigger, kind, intern(owner), intern(part), nullptr, count);
}

uintptr_t make_block(const std::vector<uintptr_t>& conditions, Kind kind, const std::string& owner,
                     const std::string& part, WrapCount& count) {
    const size_t size = conditions.size();
    if (size < 2 || size > kMaxConditions) {
        return 0;
    }
    auto* vector = static_cast<uint32_t*>(game::allocate(size * sizeof(uint32_t)));
    for (size_t i = 0; i < size; i++) {
        vector[i] = static_cast<uint32_t>(conditions[i]);
    }
    uint32_t begin = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(vector));
    uint32_t end = begin + static_cast<uint32_t>(size * sizeof(uint32_t));
    Block& block = add_block(kind, false, intern(owner), intern(part), nullptr, begin, size);
    auto* probe = static_cast<Probe*>(game::allocate(sizeof(Probe)));
    *probe = {};
    probe->vtable = reinterpret_cast<uintptr_t>(&g_and_vtable[1]);
    probe->tag = kTriggerTag;
    probe->begin = begin;
    probe->end = end;
    probe->capacity = end;
    probe->block = &block;
    count.probes++;
    return reinterpret_cast<uintptr_t>(probe);
}

std::deque<Block>& blocks() { return g_blocks; }

const std::string& text(uint32_t id) { return g_texts[id]; }

void forget_sources() { std::unordered_map<uintptr_t, Source>().swap(g_sources); }

void reset_counters() {
    Lock lock;
    for (Block& b : g_blocks) {
        b.samples = b.passed = 0;
        b.outcomes.clear();
        for (Condition& c : b.conditions) {
            c = {c.source};
        }
    }
}

double cycles_per_ms() {
    double elapsed = util::qpc_ms(util::qpc() - g_start_qpc);
    return elapsed > 0.0 ? static_cast<double>(__rdtsc() - g_start_cycles) / elapsed : 1.0;
}

}  // namespace cp::features::conditions
