/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Check when the last error of a native call is kept (unfinished)
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

interface IStep { int Go(); }
class StepA : IStep { public int Go() { return 1; } }
class StepB : IStep { public virtual int V() { return 2; } public int Go() { return 2; } }
class StepC : StepB { public override int V() { return 3; } }
class Ready { public static int Value = Environment.TickCount | 1; static Ready() { } public static int Get() { return Value; } }
class Box<T> { public T Value; public int Size() { return typeof(T).Name.Length; } }

public static class Program
{
    [DllImport("kernel32.dll")] static extern void SetLastError(int error);
    [DllImport("kernel32.dll", EntryPoint = "GetLastError")] static extern int Plain();
    [DllImport("kernel32.dll", SetLastError = true)] static extern int GetTickCount();
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int Callback(int value);
    [DllImport("kernel32.dll")] static extern bool EnumSystemLocalesW(EnumLocale callback, int flags);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate bool EnumLocale(IntPtr name);

    static int sink;
    static object target = new StepC();
    [MethodImpl(MethodImplOptions.NoInlining)] static void Nothing() { }
    [MethodImpl(MethodImplOptions.NoInlining)] static void NewMethod() { sink++; }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Library() { sink += FromLibrary.One(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void LibraryObject() { sink += new LibraryClass().Two() + LibraryClass.Ready; }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Virtual() { sink += ((StepB)target).V(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Interface() { sink += ((IStep)target).Go(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Initializer() { sink += Ready.Get(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Generic() { sink += new Box<DateTime>().Size() + new Box<string>().Size(); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Collections() { var d = new Dictionary<long, string>(); d[3] = "x"; sink += d.Count; }
    [MethodImpl(MethodImplOptions.NoInlining)] static void DelegateCall() { Func<int, int> f = x => x + 1; sink += f(2); }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Xml() { sink += new System.Xml.NameTable().Add("a").Length; }
    [MethodImpl(MethodImplOptions.NoInlining)] static void Allocate() { for (int i = 0; i < 20000; i++) sink += new byte[100].Length; }

    static void Measure(string name, Action step)
    {
        for (int i = 1; i <= 2; i++)
        {
            SetLastError(5);
            step();
            int plain = Plain();
            Console.WriteLine(name + ", time " + i + " = " + plain);
        }
    }

    static void Main()
    {
        SetLastError(0); Plain(); GetTickCount(); Marshal.GetLastWin32Error();
        Console.WriteLine("start");
        Measure("nothing", Nothing);
        Measure("new method", NewMethod);
        Measure("library method", Library);
        Measure("library object", LibraryObject);
        Measure("virtual method", Virtual);
        Measure("interface method", Interface);
        Measure("class initializer", Initializer);
        Measure("generic class", Generic);
        Measure("dictionary", Collections);
        Measure("delegate", DelegateCall);
        Measure("system library", Xml);
        Measure("allocations", Allocate);
        Measure("garbage collection", GC.Collect);
        Measure("other P/Invoke", () => GetTickCount());
        EnumLocale first = p => { sink++; return false; };
        Measure("callback", () => EnumSystemLocalesW(first, 1));
        Console.WriteLine("lasterrorkept done");
    }
}
