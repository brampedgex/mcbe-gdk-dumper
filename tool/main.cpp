#include <iostream>
#include <optional>
#include <print>
#include <filesystem>

#define NOMINMAX
#include <Windows.h>
#include <tlhelp32.h>

namespace fs = std::filesystem;

template <std::invocable T>
struct defer {
    std::optional<T> fn;

    explicit(false) defer(T fn) : fn(std::move(fn)) {}

    ~defer() {
        if (fn) {
            (*fn)();
        }
    }

    void cancel() {
        fn = std::nullopt;
    }
};

template <class T>
defer(T) -> defer<T>;

namespace {
    std::optional<UINT> findGamePid() {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE) {
            std::println(std::cerr, "CreateToolhelp32Snapshot returned INVALID_HANDLE_VALUE");
            return std::nullopt;
        }

        defer _ = [&] { CloseHandle(snapshot); };

        PROCESSENTRY32W procEntry = {};
        procEntry.dwSize = sizeof(procEntry);

        if (!Process32FirstW(snapshot, &procEntry)) {
            std::println(std::cerr, "Process32FirstW returned FALSE");
            return std::nullopt;
        }

        std::wstring_view targetName = L"Minecraft.Windows.exe";
        do {
            if (targetName == procEntry.szExeFile) {
                return procEntry.th32ProcessID;
            }
        } while (Process32NextW(snapshot, &procEntry));

        std::println(std::cerr, "Game is not running!");
        return std::nullopt;
    }

    fs::path getDllPath() {
        wchar_t pathWstr[MAX_PATH]{};
        GetModuleFileNameW(nullptr, pathWstr, MAX_PATH);

        fs::path exePath{ pathWstr };
        return exePath.parent_path() / "mcbe_gdk_dumper_dll.dll";
    }

    bool inject(UINT pid, const fs::path& dll) {
        constexpr DWORD DESIRED_ACCESS = PROCESS_CREATE_THREAD |
                                         PROCESS_QUERY_INFORMATION |
                                         PROCESS_VM_OPERATION |
                                         PROCESS_VM_READ |
                                         PROCESS_VM_WRITE;

        HANDLE process = OpenProcess(DESIRED_ACCESS, FALSE, pid);
        if (!process) {
            std::println(std::cerr, "Failed to open game process");
            return false;
        }

        defer processGuard = [&] { CloseHandle(process); };

        std::wstring pathWstr{ dll.c_str() };
        size_t pathSize = (pathWstr.length() + 1) * sizeof(wchar_t);

        void* remotePathBuf = VirtualAllocEx(
            process,
            nullptr,
            pathSize,
            MEM_RESERVE | MEM_COMMIT,
            PAGE_READWRITE);

        if (!remotePathBuf) {
            std::println(std::cerr, "Failed to allocate remote path buffer");
            return false;
        }

        defer remotePathGuard = [&] {
            VirtualFreeEx(
                process,
                remotePathBuf,
                pathSize,
                MEM_RELEASE);
        };

        {
            size_t written;
            BOOL result = WriteProcessMemory(
                process,
                remotePathBuf,
                pathWstr.data(),
                pathSize,
                &written);

            if (!result || written < pathSize) {
                std::println(std::cerr, "Failed to write remote path buffer");
                return false;
            }
        }

        HMODULE kernel32 = GetModuleHandleW(L"Kernel32.dll");
        FARPROC loadLibrary = GetProcAddress(kernel32, "LoadLibraryW");

        DWORD threadId = 0;
        HANDLE thread = CreateRemoteThread(
            process,
            nullptr,
            0,
            reinterpret_cast<LPTHREAD_START_ROUTINE>(loadLibrary),
            remotePathBuf,
            0,
            &threadId);

        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);

        return true;
    }
}

int main() {
    UINT pid;

    if (auto opt = findGamePid(); !opt) {
        std::println(std::cerr, "Failed to find the game process.");
        return 1;
    } else {
        pid = *opt;
    }

    fs::path dll = getDllPath();
    if (!fs::exists(dll)) {
        std::println(std::cerr, "The dumper DLL is not present.");
        return 1;
    }

    std::println("Injecting DLL...");

    if (!inject(pid, dll)) {
        std::println(std::cerr, "Failed to inject DLL.");
        return 1;
    }

    std::println("Success!");
    std::println("There should be a file save dialog open now. If not, something went wrong.");

    return 0;
}
