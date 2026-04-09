#include "Components/Includes.hpp"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    if (ul_reason_for_call == DLL_PROCESS_ATTACH)
    {
        // Add DLL's own directory to the search path so delay-loaded
        // torch.dll / c10.dll (and their deps) are found next to GoySDK.dll.
        char dllDir[MAX_PATH];
        GetModuleFileNameA(hModule, dllDir, MAX_PATH);
        char* lastSlash = strrchr(dllDir, '\\');
        if (lastSlash) *lastSlash = '\0';
        SetDllDirectoryA(dllDir);

        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(Core.InitializeGlobals), hModule, 0, nullptr);
    }
    if (ul_reason_for_call == DLL_PROCESS_DETACH)
    {
        GUI.Unload();
    }

    return TRUE;
}