#include <chrono>
#include <thread>
#include <print>
#include <filesystem>
#include <fstream>
#include <iostream>

#include <Windows.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Pickers.h>

#include <ShObjIdl.h>

namespace fs = std::filesystem;

namespace {
    fs::path getExePath() {
        wchar_t pathWstr[MAX_PATH]{};
        GetModuleFileNameW(nullptr, pathWstr, MAX_PATH);
        return pathWstr;
    }

    fs::path getSavePath() {
        using namespace winrt;
        using namespace Windows::Storage;
        using namespace Windows::Storage::Pickers;

        FileSavePicker savePicker;
        savePicker.FileTypeChoices().Insert(L"Executable Files", winrt::single_threaded_vector<hstring>({ L".exe" }));
        savePicker.SuggestedStartLocation(PickerLocationId::DocumentsLibrary);
        savePicker.SuggestedFileName(L"Minecraft.Windows.exe");

        struct HandleData {
            DWORD pid;
            HWND hwnd;
        } data{ GetCurrentProcessId(), nullptr };

        EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
            auto& data = *reinterpret_cast<HandleData*>(lParam);

            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);

            if (pid == data.pid && GetWindow(hwnd, GW_OWNER) == nullptr) {
                data.hwnd = hwnd;
                return FALSE;
            }

            return TRUE;
        }, reinterpret_cast<LPARAM>(&data));

        if (!data.hwnd) {
            throw std::runtime_error("couldn't find the game's HWND");
        }

        savePicker.as<IInitializeWithWindow>()->Initialize(data.hwnd);

        std::println("Select the path to dump the game executable in the save dialog.");
        StorageFile file = savePicker.PickSaveFileAsync().get();

        return std::wstring{ file.Path() };
    }

    void dump() {
        try {
            auto exe = getExePath();
            auto dump = getSavePath();

            std::ifstream in{ exe, std::ios::binary };
            std::ofstream out{ dump, std::ios::binary | std::ios::trunc };

            std::println("Copying executable, please wait...");

            out << in.rdbuf();

            std::println("Done! The console will close in a few seconds.");
        } catch (std::exception& e) {
            std::println(std::cerr, "Caught an exception while dumping: {}", e.what());
        } catch (winrt::hresult_error& e) {
            std::println(std::cerr, "Caught a WinRT error: {}", winrt::to_string(e.message()));
        }

        std::this_thread::sleep_for(std::chrono::seconds(5));
    }

    DWORD WINAPI run(LPVOID lpParam) {
        const auto dll = static_cast<HMODULE>(lpParam);

        AllocConsole();
        SetConsoleTitleW(L"MCBE GDK Dumper");

        FILE* file;
        freopen_s(&file, "CONIN$", "r", stdin);
        freopen_s(&file, "CONOUT$", "w", stdout);
        freopen_s(&file, "CONOUT$", "w", stderr);

        dump();

        fclose(stdin);
        fclose(stdout);
        fclose(stderr);
        FreeConsole();

        FreeLibraryAndExitThread(dll, 0);
    }
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        CreateThread(nullptr, 0, &run, hinstDLL, 0, nullptr);
    }

    return TRUE;
}