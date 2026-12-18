#include "../guest32/thread_compat.h"

#include <cstdio>
#include <cstdint>

// This isolated KTHREAD test does not link the full guest kernel backend.
// The SEH hooks are supplied by kernel_compat.cpp in the real guest runtime.
static volatile LONG g_exceptionHookCalls = 0;
static volatile LONG g_exitSignals = 0;
static volatile LONG g_lastExceptionCode = 0;

extern "C" int __cdecl XboxKernelHandleGuestException(EXCEPTION_POINTERS* exception) {
    InterlockedIncrement(&g_exceptionHookCalls);
    if (exception && exception->ExceptionRecord)
        InterlockedExchange(&g_lastExceptionCode,
            static_cast<LONG>(exception->ExceptionRecord->ExceptionCode));
    return EXCEPTION_EXECUTE_HANDLER;
}
extern "C" void __cdecl XboxKernelSignalGuestExit() {
    InterlockedIncrement(&g_exitSignals);
}

// This isolated thread test does not link kernel_compat.cpp. The real guest
// runtime supplies the diagnostic implementation; this test only needs a
// deterministic empty snapshot so it can exercise thread startup/SEH routing.
extern "C" void __cdecl XboxKernelGetTlsRuntimeDiagnostic(
    std::uint32_t* indexAddress, std::uint32_t* indexValue,
    std::uint32_t* patchedAccesses) {
    if (indexAddress) *indexAddress = 0;
    if (indexValue) *indexValue = 0xFFFFFFFFu;
    if (patchedAccesses) *patchedAccesses = 0;
}

static VOID NTAPI ProbeFaultStart(PVOID) {
    ULONG_PTR information[2] = { 1u, 0xDEADBEEFu };
    RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 2, information);
}

struct ThreadProbe {
    HANDLE finished = nullptr;
    volatile LONG workerRan = 0;
    volatile LONG contextValid = 0;
};

static VOID NTAPI ProbeStart(PVOID parameter) {
    auto* probe = static_cast<ThreadProbe*>(parameter);
    InterlockedExchange(&probe->workerRan, 1);
}

static VOID NTAPI ProbeSystemRoutine(XboxGuestStartRoutine startRoutine, PVOID context) {
    auto* probe = static_cast<ThreadProbe*>(context);
    XboxGuestKThread* thread = K_KeGetCurrentThread();
    const std::uintptr_t tlsBase = reinterpret_cast<std::uintptr_t>(thread->tlsData);
    const bool tlsAligned = thread->tlsData &&
        (((tlsBase + sizeof(std::uint32_t)) & 0x0Fu) == 0);
    const bool stackValid = thread->stackBase && thread->stackLimit &&
        (reinterpret_cast<std::uintptr_t>(thread->stackBase) >
         reinterpret_cast<std::uintptr_t>(thread->stackLimit));
    InterlockedExchange(&probe->contextValid, tlsAligned && stackValid ? 1 : 0);

    if (startRoutine)
        startRoutine(context);
    SetEvent(probe->finished);
}

int main() {
    XboxKernelInitializeCurrentThread();
    XboxGuestKThread* current = K_KeGetCurrentThread();
    if (!current || !current->stackBase || !current->stackLimit ||
        reinterpret_cast<std::uintptr_t>(current->stackBase) <=
            reinterpret_cast<std::uintptr_t>(current->stackLimit)) {
        std::fprintf(stderr, "FAIL: current Xbox KTHREAD stack bounds are invalid.\n");
        return 1;
    }

    ThreadProbe probe{};
    probe.finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!probe.finished) {
        std::fprintf(stderr, "FAIL: CreateEventW failed.\n");
        return 2;
    }

    HANDLE thread = nullptr;
    HANDLE threadId = nullptr;
    const LONG status = K_PsCreateSystemThreadEx(
        &thread, 0, 0x4000, 32, &threadId, ProbeStart, &probe,
        TRUE, FALSE, ProbeSystemRoutine);
    if (status != 0 || !thread || !threadId) {
        std::fprintf(stderr,
            "FAIL: PsCreateSystemThreadEx status=0x%08X handle=%p id=%p\n",
            static_cast<unsigned>(status), thread, threadId);
        CloseHandle(probe.finished);
        return 3;
    }

    if (WaitForSingleObject(probe.finished, 0) == WAIT_OBJECT_0) {
        std::fprintf(stderr, "FAIL: CREATE_SUSPENDED thread ran before resume.\n");
        CloseHandle(thread);
        CloseHandle(probe.finished);
        return 4;
    }

    if (ResumeThread(thread) == DWORD(-1) ||
        WaitForSingleObject(probe.finished, 5000) != WAIT_OBJECT_0 ||
        WaitForSingleObject(thread, 5000) != WAIT_OBJECT_0) {
        std::fprintf(stderr, "FAIL: suspended system thread did not resume/finish.\n");
        CloseHandle(thread);
        CloseHandle(probe.finished);
        return 5;
    }

    if (probe.workerRan != 1 || probe.contextValid != 1) {
        std::fprintf(stderr,
            "FAIL: workerRan=%ld contextValid=%ld\n",
            probe.workerRan, probe.contextValid);
        CloseHandle(thread);
        CloseHandle(probe.finished);
        return 6;
    }

    CloseHandle(thread);
    CloseHandle(probe.finished);

    // A title-created thread has no XboxKernelStartXbe SEH frame. Verify its
    // exception is routed through the host diagnostic hook and wakes shutdown.
    HANDLE faultThread = nullptr;
    HANDLE faultThreadId = nullptr;
    const LONG faultStatus = K_PsCreateSystemThreadEx(
        &faultThread, 0, 0x4000, 0, &faultThreadId, ProbeFaultStart, nullptr,
        FALSE, FALSE, nullptr);
    DWORD faultExitCode = 0;
    if (faultStatus != 0 || !faultThread ||
        WaitForSingleObject(faultThread, 5000) != WAIT_OBJECT_0 ||
        !GetExitCodeThread(faultThread, &faultExitCode) ||
        faultExitCode != EXCEPTION_ACCESS_VIOLATION ||
        g_exceptionHookCalls != 1 || g_exitSignals != 1 ||
        static_cast<DWORD>(g_lastExceptionCode) != EXCEPTION_ACCESS_VIOLATION) {
        std::fprintf(stderr,
            "FAIL: title-thread SEH status=0x%08X exit=0x%08lX hooks=%ld signals=%ld exception=0x%08lX\n",
            static_cast<unsigned>(faultStatus), faultExitCode,
            g_exceptionHookCalls, g_exitSignals,
            static_cast<DWORD>(g_lastExceptionCode));
        if (faultThread) CloseHandle(faultThread);
        return 7;
    }
    CloseHandle(faultThread);

    std::puts("PASS: PsCreateSystemThreadEx startup/TLS and detached-thread SEH diagnostics.");
    return 0;
}
