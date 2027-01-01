/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Check an ordinary .NET console program before and after the patches (unfinished)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Linq; using System.Net; using System.Net.Sockets; using System.Runtime.InteropServices; using System.Security.Cryptography; using System.Text; using System.Threading; using System.Threading.Tasks; using System.Xml.Linq;
static class P {
  static int bad, all; static void T(string n, Func<bool> f) { all++; string r; try { r = f() ? null : "wrong"; } catch (Exception e) { r = e.GetType().Name + ": " + e.Message; } if (r != null) { bad++; Console.WriteLine("FAIL " + n + " " + r); } }
  [DllImport("user32.dll")] static extern bool EnumWindows(Func2 f, IntPtr p); delegate bool Func2(IntPtr h, IntPtr p);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowsDirectory(StringBuilder s, int n);
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct FD { public int a, c0, c1, d0, d1, w0, w1, hi, lo, r0, r1; [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string name; [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 14)] public string alt; }
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindFirstFile(string n, out FD d); [DllImport("kernel32.dll")] static extern bool FindClose(IntPtr h);
  static async Task<int> Sum(int n) { int s = 0; for (int i = 0; i < n; i++) { await Task.Yield(); s += i; } return s; }
  static int Main() {
    T("linq", () => Enumerable.Range(1, 100).Where(x => x % 3 == 0).Select(x => x * 2).Sum() == 3366);
    T("async", () => Sum(1000).Result == 499500);
    T("parallel", () => { long s = 0; Parallel.For(0, 10000, i => Interlocked.Add(ref s, i)); return s == 49995000; });
    T("file", () => { string f = Path.GetTempFileName(); File.WriteAllText(f, "äöü שלום"); bool ok = File.ReadAllText(f) == "äöü שלום"; File.Delete(f); return ok; });
    T("xml", () => XDocument.Parse("<a><b c='1'/><b c='2'/></a>").Descendants("b").Sum(x => (int)x.Attribute("c")) == 3);
    T("sha256", () => BitConverter.ToString(SHA256.Create().ComputeHash(Encoding.ASCII.GetBytes("abc"))).Replace("-", "").StartsWith("BA7816BF"));
    T("process", () => { var i = new ProcessStartInfo("cmd.exe", "/c echo hi") { UseShellExecute = false, RedirectStandardOutput = true }; using (var p = Process.Start(i)) { string s = p.StandardOutput.ReadToEnd(); p.WaitForExit(); return s.Trim() == "hi"; } });
    T("socket", () => { var l = new TcpListener(IPAddress.Loopback, 0); l.Start(); var c = new TcpClient(); var a = l.AcceptTcpClientAsync(); c.Connect((IPEndPoint)l.LocalEndpoint); using (var s = a.Result) { s.GetStream().WriteByte(42); return c.GetStream().ReadByte() == 42; } });
    T("callback", () => { int n = 0; EnumWindows((h, p) => { n++; return true; }, IntPtr.Zero); return n > 0; });
    T("string builder", () => { var s = new StringBuilder(260); return GetWindowsDirectory(s, 260) == s.Length && s.Length > 3; });
    T("out structure", () => { FD d; IntPtr h = FindFirstFile(Environment.SystemDirectory + "\\kernel32.dll", out d); FindClose(h); return d.name.ToLower() == "kernel32.dll" && d.lo > 0; });
    T("com late bound", () => { dynamic d = Activator.CreateInstance(Type.GetTypeFromProgID("Scripting.Dictionary")); d.Add("a", 5); d.Add("b", "x"); return d.Count == 2 && d.Item("a") == 5 && d.Item("b") == "x"; });
    T("exceptions", () => { int n = 0; for (int i = 0; i < 2000; i++) try { if (i % 2 == 0) throw new InvalidOperationException(); } catch (InvalidOperationException) { n++; } finally { n++; } return n == 3000; });
    T("null reference", () => { string s = null; try { return s.Length == -1; } catch (NullReferenceException) { return true; } });
    T("gc", () => { var w = new List<WeakReference>(); for (int i = 0; i < 1000; i++) w.Add(new WeakReference(new byte[10000])); GC.Collect(); GC.WaitForPendingFinalizers(); return w.Count(x => x.IsAlive) < 100; });
    T("appdomain", () => { var d = AppDomain.CreateDomain("x"); d.DoCallBack(new CrossAppDomainDelegate(In)); AppDomain.Unload(d); return true; });
    Console.WriteLine("console {0}: {1} checks, {2} failures", IntPtr.Size * 8, all, bad); return bad; }
  static void In() { new List<int>().Add(1); } }
