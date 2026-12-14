#include "util/mem_trace.h"

#include <windows.h> // 必须先于 psapi.h

#include <psapi.h>
#include <tlhelp32.h>

#include <cstdio>
#include <mutex>
#include <share.h>
#include <thread>

namespace mem_trace {
namespace {

struct State {
    std::mutex mutex;
    FILE* file = nullptr;
    bool initialized = false;
    bool enabled = false;
    uint64_t startTick = 0;
};

State& state() {
    static State instance;
    return instance;
}

void ensureInit(State& s) {
    if (s.initialized)
        return;
    s.initialized = true;
    wchar_t flag[8] = {};
    if (GetEnvironmentVariableW(L"LYRICS_MEM_TRACE", flag, 8) == 0)
        return;
    wchar_t directory[MAX_PATH] = {};
    if (GetTempPathW(MAX_PATH, directory) == 0)
        return;
    wchar_t path[MAX_PATH * 2] = {};
    if (swprintf_s(path, L"%slyrics-mem-trace-%lu.log", directory,
                   static_cast<unsigned long>(GetCurrentProcessId())) < 0)
        return;
    // 共享读：便于运行中直接查看日志
    s.file = _wfsopen(path, L"w", _SH_DENYNO);
    if (!s.file)
        return;    s.startTick = GetTickCount64();
    s.enabled = true;
}

unsigned threadCount() {
    const DWORD pid = GetCurrentProcessId();
    unsigned count = 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return 0;
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (Thread32First(snapshot, &entry)) {
        do {
            if (entry.th32OwnerProcessID == pid)
                ++count;
        } while (Thread32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return count;
}

void record(State& s, const wchar_t* label) {
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
                              reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters)))
        return;
    DWORD handles = 0;
    GetProcessHandleCount(GetCurrentProcess(), &handles);
    const double elapsed = static_cast<double>(GetTickCount64() - s.startTick) / 1000.0;
    fwprintf(s.file,
             L"t=%7.2fs %-22s commit=%7.2fMiB peakCommit=%7.2fMiB ws=%7.2fMiB "
             L"threads=%3u handles=%4lu\n",
             elapsed, label, static_cast<double>(counters.PrivateUsage) / 1048576.0,
             static_cast<double>(counters.PeakPagefileUsage) / 1048576.0,
             static_cast<double>(counters.WorkingSetSize) / 1048576.0, threadCount(),
             static_cast<unsigned long>(handles));
    fflush(s.file);
}

} // namespace

void mark(const wchar_t* label) {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    ensureInit(s);
    if (!s.enabled || !s.file)
        return;
    record(s, label);
}

void startSampler(unsigned intervalMs, unsigned durationMs) {
    State& s = state();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        ensureInit(s);
        if (!s.enabled || !s.file)
            return;
    }
    std::thread([intervalMs, durationMs] {
        const uint64_t started = GetTickCount64();
        while (GetTickCount64() - started < durationMs) {
            Sleep(intervalMs);
            mark(L"sample");
        }
    }).detach();
}

} // namespace mem_trace
