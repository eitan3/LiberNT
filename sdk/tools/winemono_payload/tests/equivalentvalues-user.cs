/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test that embedded copies of interop structures, enumerations and delegates are the original type
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System; using System.Runtime.InteropServices; using Tv;
class Own : Plain { public override Mark Get(int n) { Mark m = base.Get(n); m.Number += 100; return m; } }
class OwnPlain : IPlain { public Mark Get(int n) { return Catalog.Make(n + 1); } }
static class U {
  static int checks, failures;
  static void T(string n, object want, Func<object> f) { object got; try { got = f(); } catch (Exception e) { got = e.GetType().Name; } checks++; bool ok = Equals(got, want); if (!ok) failures++; Console.WriteLine("{0} {1}: {2}{3}", ok ? "ok  " : "FAIL", n, got, ok ? "" : ", expected " + want); }
  static string Unchecked(Type a, Type b) { return a.IsEquivalentTo(b) + " " + b.IsEquivalentTo(a) + " " + (a == b); }
  static string Other(Type own, Func<object, object> cast) { object o = Catalog.Other(own.Name); string r = own.IsEquivalentTo(o.GetType()) + " " + own.IsInstanceOfType(o); try { cast(o); return r; } catch (InvalidCastException) { return r + " refused"; } }
  static int Main() {
    T("the structure is an embedded copy", true, () => typeof(Mark).Assembly == typeof(U).Assembly);
    T("property that returns a structure", 1003, () => Catalog.Take(Catalog.Folder));
    T("returned structure in a local", 7, () => { Mark m = Catalog.Make(7); return m.Number; });
    T("own structure as argument", 1005, () => { Mark m = new Mark(); m.Number = 5; m.Id = new Guid(5, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11); return Catalog.Take(m); });
    T("structure by reference", 42, () => { Mark m = new Mark { Number = 41 }; Catalog.Change(ref m); return m.Number; });
    T("structure as out argument", 8, () => { Mark m; Catalog.Out(out m); return m.Number; });
    T("four-byte structure", "4 3", () => { Small s = Catalog.Swap(new Small { X = 3, Y = 4 }); return s.X + " " + s.Y; });
    T("structure with a string", "a! 2", () => { Text t = Catalog.Say(new Text { S = "a", N = 1 }); return t.S + " " + t.N; });
    T("static field", 4, () => Catalog.Field.Number);
    T("write to a static field", 1009, () => { Catalog.Field = Catalog.Make(9); return Catalog.Take(Catalog.Field); });
    T("static field of an enumeration", 5, () => (int)Catalog.Shade);
    T("enumeration", 9, () => (int)Catalog.Paint(Colour.Red));
    T("own delegate as argument", 21, () => Catalog.Run(a => a * 3, 7));
    T("delegate from the library", 14, () => Catalog.Twice()(7));
    T("delegate that returns a structure", 12, () => Catalog.Marks()(12).Number);
    T("delegate cast from object", 10, () => ((Count)Catalog.TwiceObject())(5));
    T("object as delegate", true, () => Catalog.TwiceObject() is Count);
    T("array of structures", 3, () => Catalog.TakeMany(Catalog.Many()));
    T("element of an array of structures", 2, () => Catalog.Many()[1].Number);
    T("unboxing", 6, () => ((Mark)Catalog.Boxed()).Number);
    T("boxed structure is a copy", true, () => Catalog.Boxed() is Mark);
    T("unboxing an enumeration", 9, () => (int)(Colour)Catalog.BoxedColour());
    T("unboxing to nullable", 6, () => ((Mark?)Catalog.Boxed()).Value.Number);
    T("Equals of the boxed structures", false, () => { Mark m = Catalog.Make(6); return Catalog.Boxed().Equals(m); });
    T("method of a plain interface", 1003, () => Catalog.Take(((IPlain)new Plain()).Get(3)));
    T("own class implements a plain interface", 1004, () => Catalog.Take(((IPlain)new OwnPlain()).Get(3)));
    T("own class overrides", 103, () => ((Plain)new Own()).Get(3).Number);
    T("interop interface returns a structure", 3, () => ((IMarks)Marks.Create()).Get(3).Number);
    T("interop interface takes a structure", 1003, () => ((IMarks)Marks.Create()).Put(Catalog.Make(3)));
    T("interop interface changes a structure", 8, () => { Mark m = Catalog.Make(3); ((IMarks)Marks.Create()).Change(ref m); return m.Number; });
    T("interop interface with an enumeration", 9, () => (int)((IMarks)Marks.Create()).Paint(Colour.Red));
    T("IsEquivalentTo of a structure", "True True False", () => Unchecked(typeof(Mark), Catalog.MarkType));
    T("IsEquivalentTo of an enumeration", "True True False", () => Unchecked(typeof(Colour), Catalog.ColourType));
    T("IsEquivalentTo of a delegate", "True True False", () => Unchecked(typeof(Count), Catalog.CountType));
    T("IsEquivalentTo of different types", "False False False", () => Unchecked(typeof(Mark), Catalog.ColourType));
    T("IsAssignableFrom", true, () => typeof(Mark).IsAssignableFrom(Catalog.MarkType));
    T("reflection call with a boxed copy", 1003, () => typeof(Catalog).GetMethod("Take").Invoke(null, new object[] { Catalog.Make(3) }));
    T("library unboxes an own structure", 1005, () => Catalog.Unbox(Catalog.Make(5)));
    T("library calls an own delegate", 40, () => { Count f = a => a * 10; return Catalog.Call(f); });
    T("array of structures as object", "True True", () => { object o = Catalog.Many(); return (o is Mark[]) + " " + (((Mark[])o).Length == 2); });
    T("own array of structures in the library", 2, () => Catalog.TakeObjects(new object[] { new Mark[2] }));
    T("array of arrays of structures as object", "True 2", () => { object o = Catalog.Nested(); return (o is Mark[][]) + " " + ((Mark[][])o)[1][1].Number; });
    T("array of structures in an own array of arrays", 2, () => { object[] d = new Mark[1][]; d[0] = Catalog.Many(); return ((Mark[])d[0]).Length; });
    T("array of interop interfaces as object", "True 3", () => { object o = Catalog.Interfaces(); return (o is IMarks[]) + " " + ((IMarks[])o)[0].Get(3).Number; });
    T("array of other structures", "False InvalidCastException", () => { object o = Catalog.Many(); string r = (o is Small[]) + " "; try { return r + ((Small[])o).Length; } catch (InvalidCastException) { return r + "InvalidCastException"; } });
    T("delegate from the library in an own array", 10, () => { object[] d = new Count[1]; d[0] = Catalog.TwiceObject(); return ((Count)d[0])(5); });
    T("list of structures is another type", false, () => typeof(System.Collections.Generic.List<>).MakeGenericType(Catalog.MarkType) == typeof(System.Collections.Generic.List<Mark>));
    T("unboxing null", "NullReferenceException", () => ((Mark)(object)null).Number);
    T("unboxing something else", "InvalidCastException", () => ((Mark)(object)5).Number);
    T("unboxing another structure of the library", "InvalidCastException", () => ((Small)Catalog.Boxed()).X);
    T("number as enumeration", 5, () => (int)(Colour)(object)5);
    T("copy with more fields", "False False refused", () => Other(typeof(MoreFields), o => ((MoreFields)o).A));
    T("copy with another field name", "True True", () => Other(typeof(OtherName), o => ((OtherName)o).A));
    T("copy with another field type", "False False refused", () => Other(typeof(OtherType), o => ((OtherType)o).A));
    T("copy with another order of fields", "True True", () => Other(typeof(OtherOrder), o => ((OtherOrder)o).A));
    T("copy with another packing", "False False refused", () => Other(typeof(OtherPack), o => ((OtherPack)o).A));
    T("copy with other marshalling", "False False refused", () => Other(typeof(OtherMarshal), o => ((OtherMarshal)o).A));
    T("enumeration with other values", "True True", () => Other(typeof(OtherValues), o => (OtherValues)o));
    T("enumeration of another size", "False False refused", () => Other(typeof(OtherBase), o => (OtherBase)o));
    T("delegate with other arguments", "False False refused", () => Other(typeof(OtherCall), o => (OtherCall)o));
    Console.WriteLine("{0} checks, {1} failures", checks, failures); return failures;
  }
}
