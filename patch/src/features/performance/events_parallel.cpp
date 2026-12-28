#include "features/performance/events_parallel.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <intrin.h>
#include <vector>

#include "game/triggers.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"
#include "parallel/trigger_locks.h"
#include "parallel/worker_pool.h"
#include "util/clock.h"

// v2game.exe 3.04 (docs/re/systems/events.md, docs/re/systems/parallel-triggers.md):
//
//   DayTick, CALL EventManager_DailyScan (0x008A7CD0, stdcall 1, RET 4) at 0x006861E8.
//   The scan builds one CEventScope on its stack, then
//     odd days ((date - 0x029C55C0) / 24 % 2 == 1): for i in 1..countries-1, c = countries[i], idx = c+0x20;
//       skipped when idx == 0 or countries[idx] has no provinces; scope+0x08 = c+0x1C (tag), +0x0C = idx;
//       for each event e of countries[idx]+0x08..+0x0C (re-read every iteration):
//     even days: for p in 0..g_provinceSource->vt[0x24]()-1, province = world+0xACC[p], skipped when
//       province+0x12C (owner) == 0; scope+0x10 = p; for each event e of province+0x14..+0x18:
//   and per event: if e+0x30 (embedded CAndTrigger).Evaluate(scope): MTTH (0x008AE380), one Mersenne
//   Twister draw, and maybe Event_Fire (0x008A8120, thiscall 2, RET 8; CALLs at 0x008A7EF4 / 0x008A80D5),
//   which runs the event's immediate effects at once.
//
// parallel_events: before the scan, the (trigger, entity) sequence it will evaluate is listed in order and
// the trigger blocks are pointed at a private copy of the CAndTrigger vtable. When the scan calls one of
// them, the next chunk of the sequence is evaluated on the worker pool with copies of the scan's own
// scope, and each call is answered from it as long as it matches the next entry. A fired event changes
// the game, so the results computed before it are dropped and the next chunk is computed afresh. Calls
// that do not match (nested evaluations, a candidate list changed by an effect) run the original code.
// MTTH, the draw and Event_Fire stay on the game thread in the original order. Shadow mode (2) answers
// every call with the original code and compares.

namespace cp::features {

namespace {

constexpr uint32_t kScanCallRva = 0x2861E8;
constexpr uint32_t kScanRva = 0x4A7CD0;
constexpr uint32_t kFireRva = 0x4A8120;
constexpr uint32_t kFireCallRvas[] = {0x4A7EF4, 0x4A80D5};
// after the scan's `CALL EDX` (trigger) in the country pass
constexpr uint32_t kCountryEvaluateReturnRva = 0x4A7DEF;
constexpr uint32_t kProvinceEvaluateReturnRva = 0x4A7FD0;  // the same in the province pass
constexpr uint32_t kEventId = 0x0C;                        // CEvent: (type, id) at +0x08/+0x0C
constexpr uint32_t kProvinceSourcePtrRva = 0xE5870C;   // object; vt[0x24] = province count
constexpr uint32_t kCountryEvents = 0x08;              // vector<CEvent*>
constexpr uint32_t kProvinceEvents = 0x14;
constexpr uint32_t kEventTrigger = 0x30;               // embedded CAndTrigger
constexpr size_t kResyncWindow = 256;                  // entries searched ahead when the scan skipped some
constexpr size_t kVtableSlotsCopied = 16;
constexpr size_t kChunk = 1024;                        // entries evaluated per batch
constexpr int kPerTask = 16;                           // entries per worker task
constexpr int kReportEveryScans = 30;
constexpr int kMaxMismatchLogs = 20;

using CountFn = int(__fastcall*)(void* self, void* edx);

int g_mode = 0;  // 1 on, 2 shadow
game::EvaluateFn g_original_evaluate = nullptr;
uintptr_t g_fake_vtable[kVtableSlotsCopied];
uintptr_t g_and_vtable = 0;
uintptr_t g_scan = 0;
uintptr_t g_fire = 0;
uintptr_t g_country_evaluate_return = 0;
uintptr_t g_province_evaluate_return = 0;

struct Entry {
    uintptr_t self;  // the event's trigger block
    uint32_t key;    // country index (country pass) or province index
    uint32_t tag;    // country pass: the tag the scan writes to scope+0x08
    uint8_t result;
};
std::vector<Entry> g_seq;
size_t g_next = 0;        // next entry the scan should ask for
size_t g_ready_end = 0;   // results valid for [g_next, g_ready_end)
bool g_in_scan = false;
bool g_country_pass = false;
bool g_fired = false;     // an event fired since the current results were computed
int32_t g_fire_depth = 0;  // events firing right now (the scan's evaluations inside them pass through)
alignas(16) unsigned char g_template[game::kScopeBytes];

// statistics since the last report
uint64_t g_scans = 0, g_entries = 0, g_chunks = 0, g_served = 0, g_passthrough = 0, g_fires = 0;
uint64_t g_compared = 0, g_mismatches = 0, g_batch_ticks = 0;
int g_mismatch_logs = 0;

using game::read32;
using game::kScopeBuffer;
using game::kScopeBytes;
using game::kScopeProvince;
using game::kScopeTag;
using util::qpc;
using game::kWorldProvinces;
using game::kCountryTag;
using game::kCountryIndex;
using game::kCountryProvincesEnd;
using game::kProvinceOwner;
constexpr uint32_t kCountryProvincesBegin = game::kCountryProvinces;
constexpr uint32_t kWorldDate = game::kWorldDate;
constexpr uint32_t kScopeCountry = game::kScopeIndex;

inline char evaluate_original(uintptr_t self, void* scope) {
    return g_original_evaluate(reinterpret_cast<void*>(self), nullptr, scope);
}

uintptr_t g_template_origin = 0;  // address of the live scope the template was copied from

// The scope points into itself (CEventScope::ctor sets +0x24, the THIS scope, to the object), so every
// field of the template that points inside the live scope is moved to the same place in the copy.
void fill_scope(unsigned char* scope, const Entry& e) {
    std::memcpy(scope, g_template, kScopeBytes);
    uintptr_t copy = reinterpret_cast<uintptr_t>(scope);
    for (size_t off = 0; off < kScopeBytes; off += 4) {
        uint32_t value;
        std::memcpy(&value, scope + off, 4);
        if (value >= g_template_origin && value < g_template_origin + kScopeBytes) {
            value = static_cast<uint32_t>(value - g_template_origin + copy);
            std::memcpy(scope + off, &value, 4);
        }
    }
    if (g_country_pass) {
        std::memcpy(scope + kScopeTag, &e.tag, 4);
        std::memcpy(scope + kScopeCountry, &e.key, 4);
    } else {
        std::memcpy(scope + kScopeProvince, &e.key, 4);
    }
}

// Worker task: entries [base + index * kPerTask, ...) of the current chunk.
size_t g_chunk_begin = 0, g_chunk_end = 0;
void evaluate_task(int index, void*) {
    size_t begin = g_chunk_begin + static_cast<size_t>(index) * kPerTask;
    size_t end = begin + kPerTask < g_chunk_end ? begin + kPerTask : g_chunk_end;
    alignas(16) unsigned char scope[kScopeBuffer];
    for (size_t i = begin; i < end; i++) {
        Entry& e = g_seq[i];
        fill_scope(scope, e);
        e.result = evaluate_original(e.self, scope) ? 1 : 0;
    }
}

void compute_chunk(void* live_scope) {
    int64_t start = qpc();
    std::memcpy(g_template, live_scope, kScopeBytes);
    g_template_origin = reinterpret_cast<uintptr_t>(live_scope);
    g_chunk_begin = g_next;
    g_chunk_end = g_next + kChunk < g_seq.size() ? g_next + kChunk : g_seq.size();
    int tasks = static_cast<int>((g_chunk_end - g_chunk_begin + kPerTask - 1) / kPerTask);
    parallel::run(tasks, &evaluate_task, nullptr);
    g_ready_end = g_chunk_end;
    g_chunks++;
    g_batch_ticks += static_cast<uint64_t>(qpc() - start);
}

// Only the scan's own trigger call is answered from the batches; any other caller (an effect, a nested
// evaluation, code reached after an exception left the scan) runs the original code.
char __fastcall evaluate_hook(void* self, void*, void* scope) {
    uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (!g_in_scan || g_fire_depth > 0 ||
        caller != (g_country_pass ? g_country_evaluate_return : g_province_evaluate_return)) {
        return g_original_evaluate(self, nullptr, scope);
    }
    uintptr_t s = reinterpret_cast<uintptr_t>(self);
    uint32_t key =
        read32(reinterpret_cast<uintptr_t>(scope) + (g_country_pass ? kScopeCountry : kScopeProvince));
    if (g_next >= g_seq.size() || g_seq[g_next].self != s || g_seq[g_next].key != key) {
        // The scan skipped entries (a candidate list changed since it was listed): look a little ahead.
        size_t limit = g_next + kResyncWindow < g_seq.size() ? g_next + kResyncWindow : g_seq.size();
        size_t found = g_next;
        while (found < limit && (g_seq[found].self != s || g_seq[found].key != key)) {
            found++;
        }
        if (found >= limit) {
            g_passthrough++;
            return g_original_evaluate(self, nullptr, scope);
        }
        g_next = found;  // the entries in between are not used
    }
    if (g_fired) {
        g_fired = false;
        g_ready_end = g_next;  // computed before the event ran its effects
    }
    if (g_next >= g_ready_end) {
        compute_chunk(scope);
    }
    char result = static_cast<char>(g_seq[g_next].result);
    g_next++;
    if (g_mode == 2) {
        char serial = g_original_evaluate(self, nullptr, scope) ? 1 : 0;
        g_compared++;
        if (serial != result) {
            g_mismatches++;
            if (g_mismatch_logs++ < kMaxMismatchLogs) {
                char entity[24];
                if (g_country_pass) {
                    char tag[4] = {0};
                    std::memcpy(tag, &g_seq[g_next - 1].tag, 3);
                    std::snprintf(entity, sizeof(entity), "country %s", tag);
                } else {
                    std::snprintf(entity, sizeof(entity), "province %u", key);
                }
                logf("parallel_events: MISMATCH event %u for %s: serial %d, parallel %d (computed %u entries "
                     "earlier, %llu events fired today)",
                     read32(s - kEventTrigger + kEventId), entity, serial, result,
                     static_cast<unsigned>(g_next - 1 - g_chunk_begin),
                     static_cast<unsigned long long>(g_fires));
            }
        }
        return serial;
    }
    g_served++;
    return result;
}

void add_entry(uintptr_t event, uint32_t key, uint32_t tag) {
    uintptr_t block = event + kEventTrigger;
    uintptr_t vtable = read32(block);
    if (vtable == g_and_vtable) {
        *reinterpret_cast<uintptr_t*>(block) = reinterpret_cast<uintptr_t>(g_fake_vtable);
    } else if (vtable != reinterpret_cast<uintptr_t>(g_fake_vtable)) {
        return;  // not a plain CAndTrigger block: the scan's call will not reach the hook
    }
    g_seq.push_back(Entry{block, key, tag, 0});
}

// Lists, in the scan's order, every trigger it will evaluate today (as long as nothing changes).
void __cdecl scan_begin() {
    g_seq.clear();
    g_next = g_ready_end = 0;
    g_fired = false;
    g_fire_depth = 0;  // a fire that unwound past fire_done must not turn the next scan off
    uintptr_t world = game::world();
    uintptr_t manager = game::country_manager();
    if (!world || !manager) {
        return;
    }
    int32_t days =
        (static_cast<int32_t>(read32(world + kWorldDate)) - game::kDateBaseHours) / game::kHoursPerDay;
    g_country_pass = days % 2 == 1;
    uintptr_t countries = read32(manager + 4);
    if (g_country_pass) {
        int32_t count = static_cast<int32_t>(read32(manager));
        for (int32_t i = 1; i < count; i++) {
            uintptr_t c = read32(countries + i * 4);
            if (!c) {
                continue;  // empty slot of the country array (state_checksum skips them the same way)
            }
            uint32_t index = read32(c + kCountryIndex);
            if (index == 0) {
                continue;
            }
            uintptr_t owner = read32(countries + index * 4);
            if (!owner) {
                continue;
            }
            if (static_cast<int32_t>(
                    (read32(owner + kCountryProvincesEnd) - read32(owner + kCountryProvincesBegin)) &
                    0xFFFFFFFCu) <= 0) {
                continue;
            }
            uintptr_t begin = read32(owner + kCountryEvents), end = read32(owner + kCountryEvents + 4);
            for (uintptr_t it = begin; it < end; it += 4) {
                add_entry(read32(it), index, read32(c + kCountryTag));
            }
        }
    } else {
        uintptr_t source = read32(hooks::exe_addr(kProvinceSourcePtrRva));
        if (!source) {
            return;
        }
        auto count_fn = reinterpret_cast<CountFn>(read32(read32(source) + 0x24));
        int32_t count = count_fn(reinterpret_cast<void*>(source), nullptr);
        uintptr_t provinces = read32(world + kWorldProvinces);
        for (int32_t p = 0; p < count; p++) {
            uintptr_t province = read32(provinces + p * 4);
            if (!province || read32(province + kProvinceOwner) == 0) {
                continue;  // null slot (as state_checksum's hashes skip them) or unowned
            }
            uintptr_t begin = read32(province + kProvinceEvents),
                      end = read32(province + kProvinceEvents + 4);
            for (uintptr_t it = begin; it < end; it += 4) {
                add_entry(read32(it), static_cast<uint32_t>(p), 0);
            }
        }
    }
    g_entries += g_seq.size();
    g_in_scan = true;
}

void __cdecl scan_end() {
    g_in_scan = false;
    if (++g_scans % kReportEveryScans != 0) {
        return;
    }
    auto ull = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    double ms_day = util::qpc_ms(static_cast<int64_t>(g_batch_ticks)) / kReportEveryScans;
    logf("parallel_events: last %d scans: %llu triggers/day listed, %llu served, %llu passed through, %llu "
         "chunks, "
         "%llu events fired, batches %.2f ms/day (%d workers + game thread)",
         kReportEveryScans, ull(g_entries / kReportEveryScans), ull(g_served / kReportEveryScans),
         ull(g_passthrough / kReportEveryScans), ull(g_chunks), ull(g_fires), ms_day, parallel::workers());
    if (g_mode == 2) {
        logf("parallel_events: shadow: %llu compared, %llu mismatches", ull(g_compared), ull(g_mismatches));
    }
    g_entries = g_served = g_passthrough = g_chunks = g_fires = g_compared = g_mismatches = g_batch_ticks = 0;
}

void __cdecl fire_done() {
    g_fire_depth--;
    g_fired = true;
    g_fires++;
}

// DayTick's call: list the sequence, run the scan, close it. Stack at entry: [ret][world]. Registers,
// flags and XMM0-7 are kept around both helpers (CP_SAVE_ALL: scan_begin grows a std::vector and
// scan_end formats a log line, both SSE code); each restore leaves the stack as at entry, so the
// world argument is re-pushed from [esp + 4] for the scan (stdcall, RET 4) and the thunk ends with
// `RET 4` as the scan would.
__declspec(naked) void scan_thunk() {
    CP_SAVE_ALL
    __asm call scan_begin
    CP_RESTORE_ALL
    __asm {
        push dword ptr [esp + 4]
        call dword ptr [g_scan]
    }
    CP_SAVE_ALL
    __asm call scan_end
    CP_RESTORE_ALL
    __asm ret 4
}

// The scan's Event_Fire calls (ECX = event, two stack arguments: [ret][a][b] at entry; thiscall,
// RET 8). Evaluations made while the event runs pass through; afterwards the results computed before
// it are dropped. Around fire_done everything is saved (CP_SAVE_ALL), so Event_Fire's EAX and the
// flags come back untouched before the `RET 8`.
__declspec(naked) void fire_thunk() {
    __asm {
        inc dword ptr [g_fire_depth]
        push dword ptr [esp + 8]
        push dword ptr [esp + 8]
        call dword ptr [g_fire]
    }
    CP_SAVE_ALL
    __asm call fire_done
    CP_RESTORE_ALL
    __asm ret 8
}

}  // namespace

void install_events_parallel(const Config& config) {
    g_mode = config.parallel_events;
    if (g_mode != 1 && g_mode != 2) {
        logf("parallel_events: disabled");
        return;
    }
    if (!parallel::trigger_locks_ready()) {
        log_off("parallel_events: a trigger that writes could not be serialised (trigger_locks), off");
        return;
    }
    g_and_vtable = hooks::exe_addr(game::kAndTriggerVtableRva);
    g_scan = hooks::exe_addr(kScanRva);
    g_country_evaluate_return = hooks::exe_addr(kCountryEvaluateReturnRva);
    g_province_evaluate_return = hooks::exe_addr(kProvinceEvaluateReturnRva);
    g_fire = hooks::exe_addr(kFireRva);
    std::memcpy(g_fake_vtable, reinterpret_cast<const void*>(g_and_vtable), sizeof(g_fake_vtable));
    g_original_evaluate = reinterpret_cast<game::EvaluateFn>(g_fake_vtable[game::kTriggerEvaluateSlot / 4]);
    if (!hooks::expect_bytes(reinterpret_cast<uintptr_t>(g_original_evaluate), "\x55\x8B\xEC", 3) ||
        !hooks::expect_bytes(hooks::exe_addr(kScanCallRva), "\xE8", 1) ||
        !hooks::expect_bytes(g_country_evaluate_return - 2, "\xFF\xD2\x84\xC0", 4) ||  // CALL EDX; TEST AL,AL
        !hooks::expect_bytes(g_province_evaluate_return - 2, "\xFF\xD2\x84\xC0", 4)) {
        log_off("parallel_events: CAndTrigger::Evaluate %08X, the scan call %08X or its trigger calls (%08X, "
                "%08X) not "
                "recognised, feature off",
                hooks::listing_va_of(reinterpret_cast<uintptr_t>(g_original_evaluate)),
                hooks::listing_va(kScanCallRva), hooks::listing_va(kCountryEvaluateReturnRva),
                hooks::listing_va(kProvinceEvaluateReturnRva));
        return;
    }
    for (uint32_t site : kFireCallRvas) {
        if (!hooks::expect_bytes(hooks::exe_addr(site), "\xE8", 1)) {
            log_off("parallel_events: Event_Fire call %08X not recognised, feature off",
                    hooks::listing_va(site));
            return;
        }
    }
    g_fake_vtable[game::kTriggerEvaluateSlot / 4] = reinterpret_cast<uintptr_t>(&evaluate_hook);
    g_seq.reserve(1 << 16);
    // Event_Fire first: with the scan hooked but not these, a fired event would leave stale results.
    for (uint32_t site : kFireCallRvas) {
        if (!hooks::redirect_call(hooks::exe_addr(site), g_fire, reinterpret_cast<uintptr_t>(&fire_thunk))) {
            log_off("parallel_events: Event_Fire call %08X does not call Event_Fire or is already hooked, "
                    "feature off",
                    hooks::listing_va(site));
            return;  // a redirected fire site alone only marks results stale, which nothing reads
        }
    }
    if (!hooks::redirect_call(hooks::exe_addr(kScanCallRva), g_scan,
                              reinterpret_cast<uintptr_t>(&scan_thunk))) {
        log_off("parallel_events: scan call site %08X already hooked (tick_profiler?), feature off",
             hooks::listing_va(kScanCallRva));
        return;
    }
    logf("parallel_events: active (%s): the daily event scan's triggers are evaluated on worker threads",
         g_mode == 2 ? "shadow mode, the game still uses its own evaluation" : "results used");
}

}  // namespace cp::features
