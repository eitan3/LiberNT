/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Interop types for the type equivalence test
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System.Runtime.InteropServices;
[assembly: ImportedFromTypeLib("TeLib")]
[assembly: Guid("5d3f0a51-6a0e-4c53-9a55-0d7a6f3c1a01")]
namespace Te {
  [ComImport, Guid("5d3f0a51-6a0e-4c53-9a55-0d7a6f3c1a02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IOpaque { int Unused(); }
  [ComImport, Guid("5d3f0a51-6a0e-4c53-9a55-0d7a6f3c1a03"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IFactory { int First(); int Second(int a); [return: MarshalAs(UnmanagedType.IUnknown)] object Third(); int Fourth(IOpaque o); }
  [ComImport, Guid("5d3f0a51-6a0e-4c53-9a55-0d7a6f3c1a04"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IMany { int M0(int a); int M1(int a); int M2(int a); int M3(int a); int M4(int a); int M5(int a); int M6(int a); int M7(int a); int M8(int a); int M9(int a); int M10(int a); int M11(int a); int M12(int a); int M13(int a); int M14(int a); int M15(int a); int M16(int a); int M17(int a); int M18(int a); int M19(int a); int M20(int a); int M21(int a); int M22(int a); int M23(int a); int M24(int a); int M25(int a); int M26(int a); int M27(int a); int M28(int a); int M29(int a); int M30(int a); int M31(int a); int M32(int a); int M33(int a); int M34(int a); int M35(int a); int M36(int a); int M37(int a); int M38(int a); int M39(int a); }
  [ComImport, Guid("5d3f0a51-6a0e-4c53-9a55-0d7a6f3c1a05"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface INever { int N(); }
}
