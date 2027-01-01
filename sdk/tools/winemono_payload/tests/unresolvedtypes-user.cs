/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Library for the test of missing classes: classes that mention missing classes
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Collections.Generic; using System.Runtime.InteropServices; using System.Threading.Tasks;
public class Signatures { public Gone Returns() { return null; } public void Takes(Gone g) { } [Obsolete] public Gone Labelled(Gone g) { return g; } public GoneValue Value(GoneValue v) { return v; } public Task<Gone> Task1() { return null; } public void Array(Gone[] g, ref GoneValue v) { } public void Enum(GoneEnum e) { } [PreserveSig] public void Kept(Gone g) { } [DllImport("user32.dll")] public static extern int MessageBeep(GoneEnum e); public Gone Property { get; set; } [Obsolete] public Gone Property2 { get { return null; } } public event Action<Gone> Event; public int Plain() { return 7; } public T Generic<T>(Gone g) { return default(T); } public void Use() { Event(null); } }
public class Constructors { public Constructors() { } public Constructors(Gone g) { } [Obsolete] public Constructors(GoneValue g) { } public int Plain() { return 7; } }
public class Fields { public Gone F1; [Obsolete] public Gone F2; public List<Gone> F3; public int Plain() { return 7; } }
public class ValueField { public GoneValue F1; public int Plain() { return 7; } }
public class EnumField { public GoneEnum F1; public int Plain() { return 7; } }
public class ListValueField { public List<GoneValue> F1; public int Plain() { return 7; } }
public class StaticValueField { public static GoneValue F1; public int Plain() { return 7; } }
public class Implements : IPresent { public void Take(Gone g) { } public Gone Give() { return null; } public int Plain() { return 7; } }
public class ImplementsExplicit : IPresent, IOther { void IPresent.Take(Gone g) { } Gone IPresent.Give() { return null; } int IPresent.Plain() { return 7; } public int Plain() { return 7; } int IOther.Other() { return 1; } }
public class Overrides : PresentBase { public override Gone Make() { return null; } public override int Plain() { return 7; } }
public class Derives : Gone { public int Plain() { return 7; } }
public class ImplementsGone : IGone { public void X() { } public int Plain() { return 7; } }
[Gone] public class LabelledGone { [Gone] public int Plain() { return 7; } [Gone, Obsolete] public void Both() { } }
public class Async { public async Task<int> Run(Gone g) { await Task.Yield(); return g == null ? 1 : 2; } public int Plain() { return 7; } }
public class Closure { public Func<Gone> Make(Gone g) { return () => g; } public int Plain() { return 7; } }
public class ArrayFields { public Gone[] F1; public GoneValue[] F2; public Gone[,] F3; public static Gone F4; public volatile Gone F5; public int Plain() { F4 = null; F5 = F4; return F5 == null && F1 == null ? 7 : 8; } }
public class GenericField<T> { public Gone F1; public T F2; public Dictionary<T, Gone> F3; public int Plain() { return 7; } }
public class DerivesFromFields : Fields { public string F6 = "x"; public long F7 = 5; public int Sum() { return F1 == null && F6 == "x" && F7 == 5 ? 7 : 8; } }
public class FieldOfGeneric : GenericField<string> { public new int Plain() { F2 = "a"; return F1 == null && F2 == "a" && F3 == null ? 7 : 8; } }
