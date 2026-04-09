// GoySDKLoader.dll — Tiny bootstrap DLL with zero external dependencies.
// The user injects this DLL (named GoySDK.dll).  It adds its own directory
// to the DLL search path so that GoySDKCore.dll's dependencies (torch, c10)
// can be found, then loads GoySDKCore.dll which does the real work.

#include <Windows.h>
#include <cstdio>

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    if (ul_reason_for_call == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);

        // Get this DLL's directory
        char dllDir[MAX_PATH];
        if (!GetModuleFileNameA(hModule, dllDir, MAX_PATH)) {
            OutputDebugStringA("GoySDKLoader: GetModuleFileNameA failed");
            return TRUE; // Don't fail injection, just log
        }
        char* lastSlash = strrchr(dllDir, '\\');
        if (lastSlash) *lastSlash = '\0';

        // Add to search path so GoySDKCore's deps (torch.dll, c10.dll) are found
        if (!SetDllDirectoryA(dllDir)) {
            OutputDebugStringA("GoySDKLoader: SetDllDirectoryA failed");
        }

        // Build full path to the core DLL
        char corePath[MAX_PATH];
        snprintf(corePath, MAX_PATH, "%s\\GoySDKCore.dll", dllDir);

        // Load the real bot DLL — its DllMain will initialize everything
        HMODULE hCore = LoadLibraryA(corePath);
        if (!hCore)
        {
            DWORD err = GetLastError();
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "GoySDKLoader: Failed to load GoySDKCore.dll\n"
                     "Path: %s\nError: %lu (0x%08X)",
                     corePath, err, err);
            OutputDebugStringA(msg);
            MessageBoxA(NULL, msg, "GoySDK Loader Error", MB_OK | MB_ICONERROR);
        }
        else {
            OutputDebugStringA("GoySDKLoader: GoySDKCore.dll loaded successfully");
        }
    }
    return TRUE;
}
