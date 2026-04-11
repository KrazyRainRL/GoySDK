using System.Diagnostics;
using System.IO;
using Microsoft.Win32;

namespace GoyLoader.Services;

public static class ProcessFinder
{
    public const string RocketLeagueExe = "RocketLeague";

    public static IReadOnlyList<Process> FindRocketLeagueProcesses()
    {
        try
        {
            return Process.GetProcessesByName(RocketLeagueExe);
        }
        catch
        {
            return Array.Empty<Process>();
        }
    }

    public static string? TryGetSteamRocketLeaguePath()
    {
        try
        {
            using var k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam");
            var steamPath = k?.GetValue("SteamPath") as string;
            if (string.IsNullOrEmpty(steamPath))
                return null;
            steamPath = steamPath.Replace('/', '\\');
            var candidate = Path.Combine(steamPath, "steamapps", "common", "rocket league", "Binaries", "Win64", "RocketLeague.exe");
            return File.Exists(candidate) ? candidate : null;
        }
        catch
        {
            return null;
        }
    }

    public static bool TryLaunchSteamRocketLeague()
    {
        var exe = TryGetSteamRocketLeaguePath();
        if (exe == null)
            return false;
        try
        {
            Process.Start(new ProcessStartInfo
            {
                FileName = exe,
                UseShellExecute = true,
                WorkingDirectory = Path.GetDirectoryName(exe) ?? ""
            });
            return true;
        }
        catch
        {
            return false;
        }
    }
}
