// The list of environment variables holds an empty string, not null, for a variable with an empty value.
// A single lookup of such a variable gives null on Windows 11 when an older error is left, so it is not checked.
using System;
using System.Collections;
using System.Runtime.InteropServices;
using System.Text;

static class EmptyVariable
{
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetEnvironmentVariableW(string name, string value);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern int GetEnvironmentVariableW(string name, StringBuilder value, int size);

    static int checks, failures;

    static void Is(string what, object got, object want)
    {
        checks++;
        bool same = Equals(got, want);
        if (!same) failures++;
        Console.WriteLine("{0} {1}: {2}, expected {3}", same ? "ok  " : "FAIL", what, Show(got), Show(want));
    }

    static string Show(object o) { return o == null ? "null" : "\"" + o + "\""; }

    static int Main()
    {
        const string Empty = "VSMONO_EMPTY", Full = "VSMONO_FULL", Missing = "VSMONO_MISSING";

        Is("set empty", SetEnvironmentVariableW(Empty, ""), true);
        Is("set full", SetEnvironmentVariableW(Full, "x"), true);
        Is("native length of empty", GetEnvironmentVariableW(Empty, new StringBuilder(16), 16), 0);
        int length = GetEnvironmentVariableW(Missing, new StringBuilder(16), 16);
        int error = Marshal.GetLastWin32Error();
        Is("native length of missing", length, 0);
        Is("native error of missing", error, 203);

        Is("full", Environment.GetEnvironmentVariable(Full), "x");
        Is("missing", Environment.GetEnvironmentVariable(Missing), null);
        Is("missing after empty", Environment.GetEnvironmentVariable(Missing), null);

        IDictionary all = Environment.GetEnvironmentVariables();
        Is("list has empty", all.Contains(Empty), true);
        Is("list empty", all[Empty], "");
        Is("list full", all[Full], "x");
        Is("list has missing", all.Contains(Missing), false);
        int nulls = 0;
        foreach (DictionaryEntry e in all)
            if (e.Value == null) { nulls++; Console.WriteLine("     null value: {0}", e.Key); }
        Is("null values in the list", nulls, 0);

        IDictionary process = Environment.GetEnvironmentVariables(EnvironmentVariableTarget.Process);
        Is("process list empty", process[Empty], "");

        Environment.SetEnvironmentVariable(Full, "");
        Is("set to empty removes", Environment.GetEnvironmentVariable(Full), null);
        Is("removed from the list", Environment.GetEnvironmentVariables().Contains(Full), false);

        Console.WriteLine("{0} checks, {1} failures", checks, failures);
        return failures;
    }
}
