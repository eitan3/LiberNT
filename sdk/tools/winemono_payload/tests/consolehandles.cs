/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test System.Console in a process without standard handles
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.IO;
using System.Runtime.InteropServices;

static class Program
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct STARTUPINFO
    {
        public int cb;
        public string lpReserved, lpDesktop, lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2;
        public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct PROCESS_INFORMATION
    {
        public IntPtr hProcess, hThread;
        public int dwProcessId, dwThreadId;
    }

    const int STARTF_USESTDHANDLES = 0x100;
    const int CREATE_NO_WINDOW = 0x08000000;

    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcessW(string name, string commandLine, IntPtr processSecurity, IntPtr threadSecurity, bool inherit,
        int flags, IntPtr environment, string directory, ref STARTUPINFO startup, out PROCESS_INFORMATION process);
    [DllImport("kernel32")]
    static extern int WaitForSingleObject(IntPtr handle, int milliseconds);
    [DllImport("kernel32")]
    static extern bool GetExitCodeProcess(IntPtr process, out int code);
    [DllImport("kernel32")]
    static extern int SetErrorMode(int mode);
    [DllImport("kernel32")]
    static extern IntPtr GetStdHandle(int which);

    static int Child(IntPtr expected)
    {
        int passed = 64;
        if (GetStdHandle(-10) != expected || GetStdHandle(-11) != expected || GetStdHandle(-12) != expected) return 128;
        try { if (Console.In.ReadLine() == null) passed |= 1; } catch (Exception) { }
        try { Console.Out.WriteLine("nobody reads this"); Console.Error.WriteLine("nor this"); passed |= 2; } catch (Exception) { }
        try { if (Console.OpenStandardInput() == Stream.Null) passed |= 4; } catch (Exception) { }
        try { if (Console.OpenStandardOutput() == Stream.Null) passed |= 8; } catch (Exception) { }
        try { if (Console.OpenStandardError() == Stream.Null) passed |= 16; } catch (Exception) { }
        return passed;
    }

    static int Run(string argument, IntPtr handle)
    {
        var startup = new STARTUPINFO();
        PROCESS_INFORMATION process;
        int code;
        startup.cb = Marshal.SizeOf(typeof(STARTUPINFO));
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = startup.hStdOutput = startup.hStdError = handle;
        string exe = typeof(Program).Assembly.Location;
        if (!CreateProcessW(exe, "\"" + exe + "\" " + argument, IntPtr.Zero, IntPtr.Zero, false, CREATE_NO_WINDOW, IntPtr.Zero, null, ref startup, out process))
            throw new System.ComponentModel.Win32Exception();
        WaitForSingleObject(process.hProcess, -1);
        GetExitCodeProcess(process.hProcess, out code);
        return code;
    }

    static int Main(string[] args)
    {
        SetErrorMode(3);
        if (args.Length != 0) return Child(args[0] == "invalid" ? new IntPtr(-1) : IntPtr.Zero);

        int failures = 0;
        string[] names = { "Console.In is empty", "Console.Out and Console.Error accept text", "input stream is Stream.Null",
                           "output stream is Stream.Null", "error stream is Stream.Null" };
        foreach (string kind in new[] { "invalid", "null" })
        {
            int code = Run(kind, kind == "invalid" ? new IntPtr(-1) : IntPtr.Zero);
            if (code == 128) { Console.WriteLine("skip " + kind + " handles: the process did not get them"); continue; }
            for (int i = 0; i < names.Length; i++)
            {
                bool ok = (code & ~127) == 0 && (code & 64) != 0 && (code & (1 << i)) != 0;
                if (!ok) failures++;
                Console.WriteLine((ok ? "ok   " : "FAIL ") + kind + " handles: " + names[i]);
            }
        }
        Console.WriteLine(failures + " failures");
        return failures;
    }
}
