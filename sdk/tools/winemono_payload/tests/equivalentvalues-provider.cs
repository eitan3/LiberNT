/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Library that uses the original types of the type equivalence test for structures
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using Tv;
public static class Catalog {
  public static Mark Folder { get { return Make(3); } }
  public static Mark Make(int n) { return new Mark { Id = new Guid(n, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11), Number = n }; }
  public static int Take(Mark m) { return m.Number + (m.Id == new Guid(m.Number, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11) ? 1000 : 0); }
  public static void Change(ref Mark m) { m.Number++; } public static void Out(out Mark m) { m = Make(8); }
  public static Small Swap(Small s) { return new Small { X = s.Y, Y = s.X }; }
  public static Text Say(Text t) { return new Text { S = t.S + "!", N = t.N + 1 }; }
  public static int Unbox(object o) { return o is Mark ? Take((Mark)o) : -1; } public static int Call(object o) { Count f = o as Count; return f != null ? ((Count)o)(4) : -1; }
  public static int TakeObjects(object[] a) { Mark[] m = a[0] as Mark[]; return m == null ? -1 : m.Length; }
  public static Colour Paint(Colour c) { return c == Colour.Red ? Colour.Blue : Colour.None; }
  public static int Run(Count f, int a) { return f(a); } public static Count Twice() { return a => a * 2; } public static Maker Marks() { return Make; }
  public static Mark[] Many() { return new[] { Make(1), Make(2) }; } public static int TakeMany(Mark[] a) { return a[0].Number + a[1].Number; }
  public static object Nested() { return new[] { Many(), Many() }; } public static object Interfaces() { return new IMarks[] { new Marks() }; }
  public static object Boxed() { return Make(6); } public static object BoxedColour() { return Colour.Blue; }
  public static Mark Field = Make(4); public static Colour Shade = Colour.Red; public static object TwiceObject() { return Twice(); }
  public static Type MarkType { get { return typeof(Mark); } } public static Type ColourType { get { return typeof(Colour); } } public static Type CountType { get { return typeof(Count); } }
  public static object Other(string name) { Type t = typeof(Mark).Assembly.GetType("Tv." + name); return t.IsSubclassOf(typeof(Delegate)) ? Delegate.CreateDelegate(t, typeof(Catalog).GetMethod("Same")) : Activator.CreateInstance(t); } public static int Same(int a) { return a; }
}
public interface IPlain { Mark Get(int n); } public class Plain : IPlain { public virtual Mark Get(int n) { return Catalog.Make(n); } }
public class Marks : IMarks { public Mark Get(int n) { return Catalog.Make(n); } public int Put(Mark m) { return Catalog.Take(m); } public void Change(ref Mark m) { m.Number += 5; } public Colour Paint(Colour c) { return Catalog.Paint(c); } public static object Create() { return new Marks(); } }
