#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

#include "hooks.hpp"

namespace {

HMODULE g_self_module = nullptr;

DWORD WINAPI InitThread(LPVOID) {
    wchar_t mod_path[MAX_PATH] = {};
    GetModuleFileNameW(g_self_module, mod_path, MAX_PATH);
    std::filesystem::path dll_path(mod_path);
    std::filesystem::path dll_dir = dll_path.parent_path();

    stela::g_dll_dir = dll_dir.wstring();
    stela::g_cfg_path = (dll_dir / L"nr_unobstructed_stela.ini").wstring();

    if (!std::filesystem::exists(stela::g_cfg_path)) {
        stela::cfg_util::WriteDefaultIni(stela::g_cfg_path);
    }

    stela::ReloadConfig("startup");

    if (stela::GetConfigSnapshot().log_enabled) {
        std::filesystem::path log_path = dll_dir / L"nr_unobstructed_stela.log";
        std::lock_guard<std::mutex> lock(stela::g_log_mtx);
        stela::g_log_file.open(log_path, std::ios::out | std::ios::trunc);
    }

    stela::Log("============================================================");
    stela::Log("NR Unobstructed Stela v0.0.2 starting...");
    stela::Log("============================================================");

    if (stela::InitHooks()) {
        stela::Log("[Init] All core hooks initialized.");
        stela::RunConfigWatchLoop();
    } else {
        stela::Log("[Init] Initialization failed; hooks inactive.");
    }

    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self_module = hModule;
        DisableThreadLibraryCalls(hModule);
        HANDLE th = CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    } else if (reason == DLL_PROCESS_DETACH) {
        stela::g_running.store(false);
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
    return TRUE;
}
