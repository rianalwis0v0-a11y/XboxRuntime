#include "thread_compat.h"

#include <algorithm>
#include <cstring>
#include <intrin.h>
#include <cstdio>
#include <memory>
#include <mutex>
#include <new>
#include <unordered_map>
#include <vector>

namespace {
constexpr ULONG kMinimumXboxKernelStack = 0x3000u;
constexpr LONG kStatusInvalidParameter = static_cast<LONG>(0xC000000Du);
constexpr LONG kStatusInsufficientResources = static_cast<LONG>(0xC000009Au);

struct GuestThreadContext {
    XboxGuestKThread thread{};
    void* tlsAllocation = nullptr;
    void* tlsData = nullptr;
    void* crtTlsAllocation = nullptr;
    DWORD crtTlsIndex = TLS_OUT_OF_INDEXES;
    HANDLE nativeHandle = nullptr;
    DWORD threadId = 0;
    XboxGuestStartRoutine startRoutine = nullptr;
    PVOID startContext = nullptr;
    XboxGuestSystemRoutine systemRoutine = nullptr;

    ~GuestThreadContext() {
        if (tlsAllocation)
            HeapFree(GetProcessHeap(), 0, tlsAllocation);
        if (crtTlsAllocation)
            HeapFree(GetProcessHeap(), 0, crtTlsAllocation);
    }
};

struct GuestThreadStartPayload {
    std::shared_ptr<GuestThreadContext> context;
};

thread_local XboxGuestKThread g_defaultThread{};
thread_local XboxGuestKThread* g_currentThread = nullptr;
std::mutex g_threadMutex;
std::unordered_map<XboxGuestKThread*, std::shared_ptr<GuestThreadContext>> g_guestThreads;
std::mutex g_guestTlsMutex;
DWORD g_guestTlsIndex = TLS_OUT_OF_INDEXES;
std::vector<std::uint8_t> g_guestTlsTemplate;

void InitializeGuestKThread(XboxGuestKThread* thread, void* tlsData) {
    std::memset(thread, 0, sizeof(*thread));
    thread->dispatcherHeader[0] = 6;
    thread->dispatcherHeader[2] = 0x44;
    auto* waitList = reinterpret_cast<PLIST_ENTRY>(thread->dispatcherHeader + 8);
    waitList->Flink = waitList;
    waitList->Blink = waitList;
    thread->mutantListHead.Flink = &thread->mutantListHead;
    thread->mutantListHead.Blink = &thread->mutantListHead;

    ULONG_PTR lowLimit = 0;
    ULONG_PTR highLimit = 0;
    GetCurrentThreadStackLimits(&lowLimit, &highLimit);
    thread->stackBase = reinterpret_cast<PVOID>(highLimit);
    thread->stackLimit = reinterpret_cast<PVOID>(lowLimit);
    thread->kernelStack = reinterpret_cast<PVOID>(highLimit);
    thread->tlsData = tlsData;
    thread->state = 2;
    thread->npxState = 0x0A;
    thread->priority = 8;
}

XboxGuestKThread* CurrentGuestKThread() {
    if (!g_currentThread) {
        InitializeGuestKThread(&g_defaultThread, nullptr);
        g_currentThread = &g_defaultThread;
    }
    return g_currentThread;
}

DWORD RunGuestSystemRoutine(GuestThreadContext* context) {
    std::uint32_t tlsDirectory = 0, tlsIndex = 0xFFFFFFFFu;
    std::uint32_t patchedTlsAccesses = 0;
    XboxKernelGetTlsRuntimeDiagnostic(
        &tlsDirectory, &tlsIndex, &patchedTlsAccesses);
    const std::uintptr_t tlsArrayAddress =
        static_cast<std::uintptr_t>(__readfsdword(0x2Cu));
    const std::uintptr_t tlsSlotAddress = tlsArrayAddress +
        static_cast<std::uintptr_t>(tlsIndex) * sizeof(std::uint32_t);
    std::uint32_t tlsSlotValue = 0;
    SIZE_T tlsSlotRead = 0;
    const BOOL tlsSlotReadable = tlsIndex != 0xFFFFFFFFu && tlsArrayAddress &&
        ReadProcessMemory(GetCurrentProcess(),
            reinterpret_cast<const void*>(tlsSlotAddress),
            &tlsSlotValue, sizeof(tlsSlotValue), &tlsSlotRead);
    char tlsDiagnostic[256]{};
    sprintf_s(tlsDiagnostic, sizeof(tlsDiagnostic),
        "[XboxRuntime TLS] thread=%lu directory=0x%08X index=%u(0x%08X) "
        "FS:2C=%p slot=%p slotReadable=%u slotValue=%p patchedAccesses=%u "
        "KTHREAD.TlsData=%p\\n",
        GetCurrentThreadId(), tlsDirectory, tlsIndex, tlsIndex,
        reinterpret_cast<void*>(tlsArrayAddress),
        reinterpret_cast<void*>(tlsSlotAddress),
        tlsSlotReadable && tlsSlotRead == sizeof(tlsSlotValue) ? 1u : 0u,
        reinterpret_cast<void*>(static_cast<std::uintptr_t>(tlsSlotValue)),
        patchedTlsAccesses, context->tlsData);
    std::fprintf(stderr, "%s", tlsDiagnostic);
    __try {
        if (context->systemRoutine)
            context->systemRoutine(context->startRoutine, context->startContext);
        else if (context->startRoutine)
            context->startRoutine(context->startContext);
        return ERROR_SUCCESS;
    } __except(XboxKernelHandleGuestException(GetExceptionInformation())) {
        // Title-created threads run outside XboxKernelStartXbe's SEH frame.
        // Capture the fault and wake the lifecycle thread for diagnostics.
        const DWORD exitCode = GetExceptionCode();
        XboxKernelSignalGuestExit();
        return exitCode;
    }
}

DWORD WINAPI GuestSystemThreadStart(void* parameter) {
    std::unique_ptr<GuestThreadStartPayload> payload(
        static_cast<GuestThreadStartPayload*>(parameter));
    const std::shared_ptr<GuestThreadContext> context = payload->context;

    // TlsAlloc reserves a process-wide index, but each native title thread
    // needs its own copy of the XBE static TLS template.
    {
        std::lock_guard<std::mutex> lock(g_guestTlsMutex);
        if (g_guestTlsIndex != TLS_OUT_OF_INDEXES) {
            context->crtTlsIndex = g_guestTlsIndex;
            const SIZE_T bytes = g_guestTlsTemplate.size();
            context->crtTlsAllocation = HeapAlloc(
                GetProcessHeap(), HEAP_ZERO_MEMORY, bytes ? bytes : 1u);
            if (context->crtTlsAllocation && bytes)
                std::memcpy(context->crtTlsAllocation,
                            g_guestTlsTemplate.data(), bytes);
        }
    }
    if (context->crtTlsIndex != TLS_OUT_OF_INDEXES &&
        (!context->crtTlsAllocation ||
         !TlsSetValue(context->crtTlsIndex, context->crtTlsAllocation))) {
        XboxKernelSignalGuestExit();
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    InitializeGuestKThread(&context->thread, context->tlsData);
    g_currentThread = &context->thread;

    const DWORD exitCode = RunGuestSystemRoutine(context.get());
    if (context->crtTlsIndex != TLS_OUT_OF_INDEXES)
        TlsSetValue(context->crtTlsIndex, nullptr);
    g_currentThread = nullptr;
    return exitCode;
}

VOID NTAPI DefaultSystemRoutine(XboxGuestStartRoutine startRoutine, PVOID startContext) {
    if (startRoutine)
        startRoutine(startContext);
}
}

bool XboxKernelSetGuestTlsTemplate(DWORD tlsIndex, const void* data, SIZE_T size) {
    if (tlsIndex == TLS_OUT_OF_INDEXES || (size && !data)) return false;
    try {
        std::vector<std::uint8_t> copy(size);
        if (size) std::memcpy(copy.data(), data, size);
        std::lock_guard<std::mutex> lock(g_guestTlsMutex);
        g_guestTlsIndex = tlsIndex;
        g_guestTlsTemplate.swap(copy);
        return true;
    } catch (...) { return false; }
}

void XboxKernelClearGuestTlsTemplate(DWORD tlsIndex) {
    std::lock_guard<std::mutex> lock(g_guestTlsMutex);
    if (g_guestTlsIndex != tlsIndex) return;
    g_guestTlsIndex = TLS_OUT_OF_INDEXES;
    g_guestTlsTemplate.clear();
}

extern "C" XboxGuestKThread* NTAPI K_KeGetCurrentThread() {
    return CurrentGuestKThread();
}

void XboxKernelInitializeCurrentThread() {
    (void)CurrentGuestKThread();
}

HANDLE XboxKernelResolveThreadHandle(HANDLE thread) {
    XboxGuestKThread* current = CurrentGuestKThread();
    if (!thread || thread == reinterpret_cast<HANDLE>(current))
        return GetCurrentThread();

    std::lock_guard<std::mutex> lock(g_threadMutex);
    for (const auto& entry : g_guestThreads) {
        if (reinterpret_cast<HANDLE>(entry.first) == thread)
            return entry.second->nativeHandle;
    }
    return thread;
}

void XboxKernelForgetThreadHandle(HANDLE thread) {
    if (!thread)
        return;
    std::lock_guard<std::mutex> lock(g_threadMutex);
    for (auto it = g_guestThreads.begin(); it != g_guestThreads.end(); ++it) {
        if (it->second->nativeHandle == thread) {
            g_guestThreads.erase(it);
            return;
        }
    }
}

extern "C" LONG NTAPI K_PsCreateSystemThreadEx(
    PHANDLE threadHandle,
    SIZE_T threadExtensionSize,
    SIZE_T kernelStackSize,
    SIZE_T tlsDataSize,
    PHANDLE threadId,
    XboxGuestStartRoutine startRoutine,
    PVOID startContext,
    BOOLEAN createSuspended,
    BOOLEAN debuggerThread,
    XboxGuestSystemRoutine systemRoutine) {
    (void)threadExtensionSize;
    (void)debuggerThread;
    if (!threadHandle || !startRoutine)
        return kStatusInvalidParameter;
    *threadHandle = nullptr;
    if (threadId)
        *threadId = nullptr;

    std::shared_ptr<GuestThreadContext> context;
    try {
        context = std::make_shared<GuestThreadContext>();
    } catch (...) {
        return kStatusInsufficientResources;
    }

    context->startRoutine = startRoutine;
    context->startContext = startContext;
    context->systemRoutine = systemRoutine;

    if (tlsDataSize) {
        if (tlsDataSize > static_cast<SIZE_T>(0x7FFFFFF0u))
            return kStatusInsufficientResources;
        context->tlsAllocation = HeapAlloc(
            GetProcessHeap(), HEAP_ZERO_MEMORY, tlsDataSize + 15u);
        if (!context->tlsAllocation)
            return kStatusInsufficientResources;

        const std::uintptr_t raw = reinterpret_cast<std::uintptr_t>(
            context->tlsAllocation);
        const std::uintptr_t alignedTls = (raw + sizeof(std::uint32_t) + 15u) &
                                          ~std::uintptr_t(15u);
        context->tlsData = reinterpret_cast<void*>(
            alignedTls - sizeof(std::uint32_t));
    }

    const SIZE_T stackSize = std::max<SIZE_T>(
        kernelStackSize, static_cast<SIZE_T>(kMinimumXboxKernelStack));
    auto* payload = new (std::nothrow) GuestThreadStartPayload{context};
    if (!payload)
        return kStatusInsufficientResources;

    DWORD nativeThreadId = 0;
    HANDLE nativeThread = CreateThread(
        nullptr, stackSize, GuestSystemThreadStart, payload,
        CREATE_SUSPENDED, &nativeThreadId);
    if (!nativeThread) {
        delete payload;
        return kStatusInsufficientResources;
    }

    context->nativeHandle = nativeThread;
    context->threadId = nativeThreadId;
    try {
        std::lock_guard<std::mutex> lock(g_threadMutex);
        g_guestThreads.emplace(&context->thread, context);
    } catch (...) {
        TerminateThread(nativeThread, ERROR_NOT_ENOUGH_MEMORY);
        WaitForSingleObject(nativeThread, INFINITE);
        delete payload;
        CloseHandle(nativeThread);
        return kStatusInsufficientResources;
    }

    *threadHandle = nativeThread;
    if (threadId) {
        *threadId = reinterpret_cast<HANDLE>(
            static_cast<std::uintptr_t>(nativeThreadId));
    }

    if (!createSuspended && ResumeThread(nativeThread) == DWORD(-1)) {
        XboxKernelForgetThreadHandle(nativeThread);
        *threadHandle = nullptr;
        if (threadId)
            *threadId = nullptr;
        TerminateThread(nativeThread, ERROR_GEN_FAILURE);
        WaitForSingleObject(nativeThread, INFINITE);
        delete payload;
        CloseHandle(nativeThread);
        return kStatusInsufficientResources;
    }

    return 0;
}

extern "C" LONG NTAPI K_PsCreateSystemThread(
    PHANDLE threadHandle,
    PHANDLE threadId,
    XboxGuestStartRoutine startRoutine,
    PVOID startContext,
    BOOLEAN debuggerThread) {
    return K_PsCreateSystemThreadEx(
        threadHandle, 0, kMinimumXboxKernelStack, 0, threadId,
        startRoutine, startContext, FALSE, debuggerThread, DefaultSystemRoutine);
}
