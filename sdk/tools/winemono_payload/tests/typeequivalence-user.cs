/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test casts and calls through an embedded copy of an interop type
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Runtime.InteropServices; using Te;
static class U {
  [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Number(IntPtr self, int a, out int result);
  [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Plain(IntPtr self, out int result);
  static T Slot<T>(IntPtr p, int n) { return (T)(object)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(Marshal.ReadIntPtr(p), n * IntPtr.Size), typeof(T)); }
  static bool Same(object o, Type copy, string name) {
    IntPtr mine = Marshal.GetComInterfaceForObject(o, copy), own = Marshal.GetComInterfaceForObject(o, o.GetType().GetInterface(name));
    bool r = mine == own; Marshal.Release(mine); Marshal.Release(own); return r; }
  static int bad; static void C(string n, bool ok) { Console.WriteLine((ok ? "ok   " : "FAIL ") + n); if (!ok) bad++; }
  static void T(string n, Func<bool> f) { bool r = false; try { r = f(); } catch (Exception e) { n += " [" + e.GetType().Name + "]"; } C(n, r); }
  static bool Report(bool value) { Console.WriteLine("value " + value); return value; }
  static int Main() {
    object o = Maker.Make(); Type mine = typeof(IFactory);
    C("interface is an embedded copy", mine.Assembly == typeof(U).Assembly);
    T("as", () => (o as IFactory) != null);
    T("is", () => o is IFactory);
    T("cast", () => ((IFactory)o) != null);
    T("call after a gap", () => ((IFactory)o).Second(21) == 42);
    T("object result cast to second copy", () => (((IFactory)o).Third() as IOpaque) != null);
    T("copy passed as argument", () => ((IFactory)o).Fourth((IOpaque)((IFactory)o).Third()) == 11);
    T("many calls, with gaps", () => { IMany m = (IMany)o; for (int r = 0; r < 3; r++) {
      if (m.M1(1) != 101) return false;
      if (m.M2(2) != 202) return false;
      if (m.M4(4) != 404) return false;
      if (m.M5(5) != 505) return false;
      if (m.M7(7) != 707) return false;
      if (m.M8(8) != 808) return false;
      if (m.M10(10) != 1010) return false;
      if (m.M11(11) != 1111) return false;
      if (m.M13(13) != 1313) return false;
      if (m.M14(14) != 1414) return false;
      if (m.M16(16) != 1616) return false;
      if (m.M17(17) != 1717) return false;
      if (m.M19(19) != 1919) return false;
      if (m.M20(20) != 2020) return false;
      if (m.M22(22) != 2222) return false;
      if (m.M23(23) != 2323) return false;
      if (m.M25(25) != 2525) return false;
      if (m.M26(26) != 2626) return false;
      if (m.M28(28) != 2828) return false;
      if (m.M29(29) != 2929) return false;
      if (m.M31(31) != 3131) return false;
      if (m.M32(32) != 3232) return false;
      if (m.M34(34) != 3434) return false;
      if (m.M35(35) != 3535) return false;
      if (m.M37(37) != 3737) return false;
      if (m.M38(38) != 3838) return false; } return true; });
    T("own interface still works", () => { ((IDisposable)o).Dispose(); return true; });
    T("delegate on a copied method", () => { Func<int, int> f = ((IMany)o).M7; return f(7) == 707 && f(8) == 807; });
    T("not implemented gives null", () => (o as INever) == null);
    T("plain object gives null", () => (new object() as IFactory) == null);
    T("array element", () => { IFactory[] a = new IFactory[1]; a[0] = (IFactory)o; object[] b = a; b[0] = o; return a[0].Second(1) == 2; });
    T("IsEquivalentTo", () => { Type other = o.GetType().GetInterface("Te.IFactory"); return other != mine && mine.IsEquivalentTo(other); });
    T("IsEquivalentTo of an array", () => { Type other = o.GetType().GetInterface("Te.IFactory"); return Report(mine.MakeArrayType().IsEquivalentTo(other.MakeArrayType())); });
    T("IsEquivalentTo of a list is false", () => { Type other = o.GetType().GetInterface("Te.IFactory"), list = typeof(System.Collections.Generic.List<>); return !Report(list.MakeGenericType(mine).IsEquivalentTo(list.MakeGenericType(other))); });
    T("IsEquivalentTo of other types", () => { Type other = o.GetType().GetInterface("Te.IMany"); return !mine.IsEquivalentTo(other) && !mine.IsEquivalentTo(typeof(object)) && !mine.IsEquivalentTo(null) && mine.IsEquivalentTo(mine) && !typeof(int).IsEquivalentTo(typeof(uint)); });
    T("IsAssignableFrom", () => mine.IsAssignableFrom(o.GetType()));
    T("IsInstanceOfType", () => mine.IsInstanceOfType(o));
    object q = ((IFactory)o).Third();
    T("COM pointer of an empty copy", () => Same(q, typeof(IOpaque), "Te.IOpaque"));
    T("COM pointer of a copy with gaps", () => Same(o, typeof(IFactory), "Te.IFactory"));
    T("COM pointer of a copy with many gaps", () => Same(o, typeof(IMany), "Te.IMany"));
    /* without the right table these calls would crash */
    T("native call through an empty copy", () => { if (!Same(q, typeof(IOpaque), "Te.IOpaque")) return false; IntPtr p = Marshal.GetComInterfaceForObject(q, typeof(IOpaque)); int v; int h = Slot<Plain>(p, 3)(p, out v); Marshal.Release(p); return h == 0 && v == 7; });
    T("native call after a gap", () => { if (!Same(o, typeof(IFactory), "Te.IFactory")) return false; IntPtr p = Marshal.GetComInterfaceForObject(o, typeof(IFactory)); int v; int h = Slot<Number>(p, 4)(p, 21, out v); Marshal.Release(p); return h == 0 && v == 42; });
    T("native call after many gaps", () => { if (!Same(o, typeof(IMany), "Te.IMany")) return false; IntPtr p = Marshal.GetComInterfaceForObject(o, typeof(IMany)); int v; int h = Slot<Number>(p, 3 + 38)(p, 38, out v); Marshal.Release(p); return h == 0 && v == 3838; });
    Console.WriteLine(bad + " failures"); return bad;
  }
}
