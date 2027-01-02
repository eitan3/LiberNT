/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Get one System.Type object for one type, whichever way leads to it
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
using System;
using System.Collections.Generic;
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

public class Base<T> { public T[] Array; public Base<T> Self; public class Inner { public Base<T> Outer; } public struct Value { public T Item; } }
public class Derived<T> : Base<T> { }
public class Closed : Base<int> { public volatile int Modified; }
public class First { public class Same { } public Same Field; }
public class Second { public class Same { } public Same Field; }

[ComImport, Guid("6c8c5a41-3d9a-4d0e-9a5d-5f0a1a1c2e02"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown), TypeIdentifier]
public interface ICopied { void Call(); }

public class Remote : MarshalByRefObject
{
    public int Touch() { int n = 0; foreach (Type t in typeof(Program).Assembly.GetTypes()) n += t.MakeArrayType().GetHashCode() != 0 ? 1 : 0; return n; }
}

public static unsafe class Program
{
    static int checks, failures;
    static void Check(string name, bool ok) { checks++; if (!ok) failures++; Console.WriteLine((ok ? "ok   " : "FAIL ") + name); }
    static void Same(string name, Type a, Type b) { Check(name, ReferenceEquals(a, b) && a.Equals(b) && a.GetHashCode() == b.GetHashCode()); }

    static void Main()
    {
        Type open = typeof(Base<>), argument = open.GetGenericArguments()[0];
        Same("generic type and its instance with its own parameters", open, open.MakeGenericType(argument));
        Same("generic type through a field", open, open.GetField("Self").FieldType);
        Same("nested generic type back to its outer type", typeof(Base<>.Inner).GetField("Outer").FieldType, open.MakeGenericType(typeof(Base<>.Inner).GetGenericArguments()));
        Same("closed base class", typeof(Closed).BaseType, typeof(Base<int>));
        Same("closed from the open base class", typeof(Derived<int>).BaseType, typeof(Base<int>));
        Check("open base class is another type", typeof(Derived<>).BaseType != open && typeof(Derived<>).BaseType.GetGenericTypeDefinition() == open);
        Same("closed nested value type", typeof(Base<string>.Value), typeof(Base<>.Value).MakeGenericType(typeof(string)));
        Same("array", typeof(Base<int>).GetField("Array").FieldType, typeof(int[]));
        Same("array of a class", typeof(First.Same[]), typeof(First.Same).MakeArrayType());
        Same("array with two dimensions", typeof(First.Same[,]), typeof(First.Same).MakeArrayType(2));
        Check("vector and array with one dimension differ", typeof(First.Same[]) != typeof(First.Same).MakeArrayType(1));
        Same("pointer", typeof(Guid*), typeof(Guid).MakePointerType());
        Same("reference", typeof(int).MakeByRefType(), typeof(int).GetMethod("TryParse", new Type[] { typeof(string), typeof(int).MakeByRefType() }).GetParameters()[1].ParameterType);
        Same("reference to a class", typeof(First.Same).MakeByRefType(), Type.GetType("First+Same&"));
        Same("field with a modifier", typeof(Closed).GetField("Modified").FieldType, typeof(int));
        Check("classes with one name are two types", typeof(First.Same) != typeof(Second.Same) && typeof(First).GetField("Field").FieldType == typeof(First.Same) && typeof(Second).GetField("Field").FieldType == typeof(Second.Same));

        List<KeyValuePair<Type, int>> all = new List<KeyValuePair<Type, int>>(); HashSet<Type> different = new HashSet<Type>(); bool same = true;
        foreach (Type t in typeof(object).Assembly.GetTypes()) { all.Add(new KeyValuePair<Type, int>(t, t.GetHashCode())); different.Add(t); }
        GC.Collect(); GC.WaitForPendingFinalizers();
        int i = 0; foreach (Type t in typeof(object).Assembly.GetTypes()) { same &= ReferenceEquals(t, all[i].Key) && t.GetHashCode() == all[i].Value && ReferenceEquals(Type.GetTypeFromHandle(t.TypeHandle), t); i++; }
        Check("every type of the core library keeps its object and hash code", same && different.Count == all.Count && i == all.Count);

        Same("type found through a forward", Type.GetType("System.TimeZoneInfo, System.Core, Version=4.0.0.0, Culture=neutral, PublicKeyToken=b77a5c561934e089"), typeof(TimeZoneInfo));
        Assembly copy = Assembly.Load(System.IO.File.ReadAllBytes(typeof(Program).Assembly.Location)); Type copied = copy.GetType("ICopied");
        Check("copied COM interface is equivalent", copied.IsEquivalentTo(typeof(ICopied)) && typeof(ICopied).IsEquivalentTo(copied));
        Check("copied COM interface keeps its own type object", copied != typeof(ICopied) && ReferenceEquals(copied, copy.GetType("ICopied")) && ReferenceEquals(Type.GetTypeFromHandle(copied.TypeHandle), copied));
        Check("arrays of both interfaces are two types", copied.MakeArrayType() != typeof(ICopied[]) && ReferenceEquals(copied.MakeArrayType(), copied.MakeArrayType()));

        AssemblyBuilder assembly = AppDomain.CurrentDomain.DefineDynamicAssembly(new AssemblyName("Dynamic"), AssemblyBuilderAccess.Run);
        ModuleBuilder module = assembly.DefineDynamicModule("Dynamic");
        TypeBuilder[] builders = new TypeBuilder[50], inner = new TypeBuilder[50]; Type[] arrays = new Type[50], made = new Type[50], madeInner = new Type[50]; bool found = true, nested = true, kinds = true;
        for (i = 0; i < 50; i++)
        {
            builders[i] = module.DefineType("N" + i + ".Same", TypeAttributes.Public); arrays[i] = typeof(List<>).MakeGenericType(builders[i]);
            builders[i].SetParent(i % 2 == 0 ? typeof(ValueType) : typeof(object));
            if (i % 2 == 0) builders[i].DefineField("Number", typeof(int), FieldAttributes.Public);
            inner[i] = builders[i].DefineNestedType("<>c", TypeAttributes.NestedPublic); inner[i].DefineField("Back", builders[i].MakeArrayType(), FieldAttributes.Public);
        }
        for (i = 0; i < 50; i++) { made[i] = builders[i].CreateType(); madeInner[i] = inner[i].CreateType(); }
        for (i = 0; i < 50; i++)
        {
            found &= ReferenceEquals(module.GetType("N" + i + ".Same"), made[i]) && ReferenceEquals(Type.GetTypeFromHandle(made[i].TypeHandle), made[i]) && ReferenceEquals(Activator.CreateInstance(made[i]).GetType(), made[i]);
            kinds &= made[i].IsValueType == (i % 2 == 0);
            nested &= ReferenceEquals(made[i].GetNestedType("<>c"), madeInner[i]) && ReferenceEquals(madeInner[i].GetField("Back").FieldType, made[i].MakeArrayType()) && ReferenceEquals(Activator.CreateInstance(madeInner[i]).GetType(), madeInner[i]);
        }
        Check("classes built at run time are found again", found);
        Check("classes that became value types later", kinds);
        Check("nested classes built at run time", nested);

        AppDomain domain = AppDomain.CreateDomain("Second"); int touched = ((Remote)domain.CreateInstanceAndUnwrap(typeof(Remote).Assembly.FullName, "Remote")).Touch(); AppDomain.Unload(domain);
        GC.Collect(); GC.WaitForPendingFinalizers(); Type again = typeof(First.Same).MakeArrayType();
        Check("types after another domain was unloaded", touched == typeof(Program).Assembly.GetTypes().Length && ReferenceEquals(again, typeof(First.Same[])));
        Console.WriteLine("{0} checks, {1} failures", checks, failures);
        Environment.Exit(failures);
    }
}
