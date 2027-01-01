/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Print what Type.InvokeMember finds (unfinished)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Reflection; static class P { static void T(string n, params object[] a) { string r; try { r = "" + typeof(string).InvokeMember(n, BindingFlags.IgnoreCase | BindingFlags.Public | BindingFlags.InvokeMethod | BindingFlags.Instance, Type.DefaultBinder, "abcabc", a, System.Globalization.CultureInfo.InvariantCulture); } catch (Exception e) { r = e.GetType().Name + ": " + e.Message; } Console.WriteLine(n + "(" + string.Join(",", a) + ") = " + r); }
static void Main() { T("StartsWith", "a"); T("StartsWith", 'a'); T("StartsWith", "a", "Ordinal"); T("StartsWith", "a", StringComparison.Ordinal); T("StartsWith", "a", "b"); T("StartsWith", "A", true, null); T("IndexOf", "b"); T("IndexOf", "b", 2); T("IndexOf", 'b'); T("Substring", 1); T("Substring", "1"); T("Substring", 1L); T("Substring", (short)1); T("Replace", "a", "x"); T("Replace", 'a', 'x'); T("Contains", "bc"); T("nothing", "a"); T("TrimEnd", 'c'); T("TrimEnd", new object[] { new[] { 'c' } }); T("Split", ';'); } }
