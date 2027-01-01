/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Interop library with structures, enumerations and delegates for the type equivalence test
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System.Runtime.InteropServices;
[assembly: ImportedFromTypeLib("TvLib")]
[assembly: Guid("6b1f2a61-7a0e-4c53-9a55-0d7a6f3c1b01")]
namespace Tv {
  public struct Mark { public System.Guid Id; public int Number; }
  public struct Small { public short X; public short Y; }
  public struct Text { [MarshalAs(UnmanagedType.BStr)] public string S; public int N; }
#if CHANGED
  public struct MoreFields { public int A; public int B; public int C; }
  public struct OtherName { public int A; public int Z; }
  public struct OtherType { public int A; public float B; }
  public struct OtherOrder { public int B; public int A; }
  [StructLayout(LayoutKind.Sequential, Pack = 1)] public struct OtherPack { public short A; public int B; }
  public struct OtherMarshal { public int A; [MarshalAs(UnmanagedType.LPWStr)] public string B; }
  public enum OtherValues { None, One = 2 }
  public enum OtherBase : byte { None, One }
  public delegate int OtherCall(long a);
#else
  public struct MoreFields { public int A; public int B; }
  public struct OtherName { public int A; public int B; }
  public struct OtherType { public int A; public int B; }
  public struct OtherOrder { public int A; public int B; }
  public struct OtherPack { public short A; public int B; }
  public struct OtherMarshal { public int A; public string B; }
  public enum OtherValues { None, One }
  public enum OtherBase { None, One }
  public delegate int OtherCall(int a);
#endif
  public enum Colour { None, Red = 5, Blue = 9 }
  public delegate int Count(int a);
  public delegate Mark Maker(int n);
  [ComImport, Guid("6b1f2a61-7a0e-4c53-9a55-0d7a6f3c1b02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IMarks { Mark Get(int n); int Put(Mark m); void Change(ref Mark m); Colour Paint(Colour c); }
}
