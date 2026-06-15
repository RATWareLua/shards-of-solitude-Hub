#include <Windows.h>
#include "MinHook.h"
#include "hook/dxgi_hook.h"

static HMODULE g_self = nullptr;

// для manual-map/hidden module FreeLibraryAndExitThread крашить
// бо LdrUnloadDll не бачить наш модуль в PEB
[[noreturn]] static void safe_exit()
{
    if (g_self)
    {
        HMODULE found = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(g_self), &found);
        if (found == g_self)
            FreeLibraryAndExitThread(g_self, 0);
    }
    ExitThread(0);
}

static DWORD WINAPI main_thread(LPVOID)
{
    MH_STATUS s = MH_Initialize();
    if (s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED)
        safe_exit();

    if (!hook::init())
    {
        MH_Uninitialize();
        safe_exit();
    }

    while (!(GetAsyncKeyState(VK_END) & 1))
        Sleep(40);

    hook::shutdown();
    Sleep(150);
    MH_Uninitialize();
    safe_exit();
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_self = hModule;
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, main_thread, nullptr, 0, nullptr);
    }
    return TRUE;
}
