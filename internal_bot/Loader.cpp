#include <Windows.h>
#include <cstdio>

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    if (ul_reason_for_call == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);

        // Get our DLL directory using wide-char API to handle long paths.
        WCHAR dllDir[1024];
        DWORD len = GetModuleFileNameW(hModule, dllDir, _countof(dllDir));
        if (len == 0 || len >= _countof(dllDir)) {
            OutputDebugStringA("Loader: GetModuleFileNameW failed or path too long");
            return TRUE;
        }
        WCHAR* lastSlash = wcsrchr(dllDir, L'\\');
        if (lastSlash) *lastSlash = L'\0';

        // Set DLL search path so LibTorch/ViGEm DLLs resolve from our directory.
        if (!SetDllDirectoryW(dllDir)) {
            OutputDebugStringA("Loader: SetDllDirectoryW failed");
        }

        // Build path to GoySDKCore.dll and load it.
        WCHAR corePath[1024];
        _snwprintf_s(corePath, _countof(corePath), _TRUNCATE, L"%s\\GoySDKCore.dll", dllDir);

        HMODULE hCore = LoadLibraryW(corePath);
        if (!hCore)
        {
            DWORD err = GetLastError();
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "Loader: Failed to load GoySDKCore.dll\nError: %lu (0x%08X)",
                     err, err);
            OutputDebugStringA(msg);
            MessageBoxA(NULL, msg, "Loader Error", MB_OK | MB_ICONERROR);
        }
        else {
            OutputDebugStringA("Loader: GoySDKCore.dll loaded successfully");
        }
    }
    return TRUE;
}
