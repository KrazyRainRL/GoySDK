using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using GoyLoader.Native;

namespace GoyLoader.Services;

public static class DllInjector
{
    public static void InjectLoadLibrary(int processId, string absoluteDllPath)
    {
        if (!Path.IsPathRooted(absoluteDllPath))
            throw new ArgumentException("DLL path must be absolute.", nameof(absoluteDllPath));
        if (!File.Exists(absoluteDllPath))
            throw new FileNotFoundException("DLL not found.", absoluteDllPath);

        var pathBytes = NativeMethods.Utf16NullTerminated(absoluteDllPath);
        var hProcess = NativeMethods.OpenProcess(NativeMethods.ProcessInjectAccess, false, processId);
        if (hProcess == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "OpenProcess failed (try running the loader as Administrator).");

        IntPtr remoteMem = IntPtr.Zero;
        IntPtr hThread = IntPtr.Zero;
        try
        {
            remoteMem = NativeMethods.VirtualAllocEx(
                hProcess,
                IntPtr.Zero,
                (uint)pathBytes.Length,
                NativeMethods.MemCommit | NativeMethods.MemReserve,
                NativeMethods.PageReadwrite);
            if (remoteMem == IntPtr.Zero)
                throw new Win32Exception(Marshal.GetLastWin32Error(), "VirtualAllocEx failed.");

            if (!NativeMethods.WriteProcessMemory(hProcess, remoteMem, pathBytes, (uint)pathBytes.Length, out _))
                throw new Win32Exception(Marshal.GetLastWin32Error(), "WriteProcessMemory failed.");

            var k32 = NativeMethods.GetModuleHandleW("kernel32.dll");
            if (k32 == IntPtr.Zero)
                throw new Win32Exception(Marshal.GetLastWin32Error(), "GetModuleHandle(kernel32) failed.");

            var loadLib = NativeMethods.GetProcAddress(k32, "LoadLibraryW");
            if (loadLib == IntPtr.Zero)
                throw new Win32Exception(Marshal.GetLastWin32Error(), "GetProcAddress(LoadLibraryW) failed.");

            hThread = NativeMethods.CreateRemoteThread(hProcess, IntPtr.Zero, 0, loadLib, remoteMem, 0, out _);
            if (hThread == IntPtr.Zero)
                throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateRemoteThread failed.");

            var wait = NativeMethods.WaitForSingleObject(hThread, 30_000);
            if (wait != 0)
                throw new TimeoutException("Remote LoadLibraryW did not complete in time.");

            if (!NativeMethods.GetExitCodeThread(hThread, out var exitCode) || exitCode == IntPtr.Zero)
                throw new InvalidOperationException("LoadLibraryW returned NULL in the target process (missing dependencies or wrong architecture).");
        }
        finally
        {
            if (hThread != IntPtr.Zero)
                NativeMethods.CloseHandle(hThread);
            if (remoteMem != IntPtr.Zero)
                NativeMethods.VirtualFreeEx(hProcess, remoteMem, 0, NativeMethods.MemRelease);
            NativeMethods.CloseHandle(hProcess);
        }
    }

    public static string FormatProcessLine(Process p)
    {
        try
        {
            return $"{p.ProcessName}.exe (PID {p.Id})";
        }
        catch
        {
            return $"PID {p.Id}";
        }
    }
}
