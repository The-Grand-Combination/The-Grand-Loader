#include <windows.h>

#include <vector>

#include "parallel/worker_pool.h"
#include "test.h"
#include "tgl/support/cpu_info.h"

namespace {

struct Batch {
    std::vector<LONG> runs;
    volatile LONG inside = 0;
};

void count_task(int index, void* context) {
    auto* batch = static_cast<Batch*>(context);
    InterlockedIncrement(&batch->inside);
    if (index % 7 == 0) {
        for (int i = 0; i < 200; i++) {
            YieldProcessor();
        }
    }
    InterlockedIncrement(&batch->runs[index]);
    InterlockedDecrement(&batch->inside);
}

void slow_task(int, void* context) {
    Sleep(5);
    InterlockedIncrement(static_cast<volatile LONG*>(context));
}

DWORD WINAPI spin(void* stop) {
    while (!*static_cast<volatile LONG*>(stop)) {
        YieldProcessor();
    }
    return 0;
}

// Every index exactly once and nobody still inside a task when run() returns. The batch lives on the stack
// and dies at once, so a worker that came late to it would touch freed memory.
int bad_batches(int batches) {
    int bad = 0;
    for (int n = 0; n < batches; n++) {
        Batch batch;
        batch.runs.assign(1 + n % 40, 0);
        cp::parallel::run(static_cast<int>(batch.runs.size()), &count_task, &batch);
        bool ok = batch.inside == 0;
        for (LONG runs : batch.runs) {
            ok = ok && runs == 1;
        }
        bad += !ok;
    }
    return bad;
}

}  // namespace

TEST(worker_pool_runs_every_task_once) {
    CHECK(bad_batches(20000) == 0);
}

TEST(worker_pool_runs_every_task_once_on_a_busy_machine) {
    volatile LONG stop = 0;
    std::vector<HANDLE> threads;
    for (int i = tgl::read_cpu_info().logical; i > 0; i--) {
        threads.push_back(CreateThread(nullptr, 0, &spin, const_cast<LONG*>(&stop), 0, nullptr));
    }
    int bad = bad_batches(3000);
    stop = 1;
    for (HANDLE thread : threads) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
    CHECK(bad == 0);
}

TEST(worker_pool_waits_for_tasks_that_started) {
    volatile LONG done = 0;
    for (int n = 1; n <= 20; n++) {
        cp::parallel::run(16, &slow_task, const_cast<LONG*>(&done));
        CHECK(done == n * 16);
    }
}

TEST(cpu_info_is_plausible) {
    tgl::CpuInfo cpu = tgl::read_cpu_info();
    CHECK(!cpu.name.empty());
    CHECK(cpu.cores >= 1 && cpu.cores <= cpu.logical);
    CHECK(cp::parallel::workers() < cpu.logical);
}
