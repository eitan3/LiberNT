/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test reflection on classes that mention classes of a missing library
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;

static class Program
{
    const BindingFlags All = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static | BindingFlags.DeclaredOnly;

    /* Mono loads these classes and Windows refuses them. */
    static readonly string[] OnlyMono = { "EnumField", "Implements", "ImplementsExplicit", "Overrides", "StaticValueField", "ValueField" };
    /* Mono answers these differently: the line, or "" for all of them, and the start of the value. */
    static readonly string[,] Known =
    {
        { "", "made " },
        { "GetTypes", "" },
        { "GetType Derives", "" },
        { "GetType ImplementsGone", "" },
        { "ArrayFields create", "" },
        { "FieldOfGeneric create", "" },
        { "LabelledGone.Both", "IsDefined " },
        { "LabelledGone.Both", "inherit " },
        { "LabelledGone.Both", "Attribute.IsDefined " },
        { "Signatures.Generic", "delegate " },
    };

    /* Constructors share one name, so a name can have several lines. */
    static readonly Dictionary<string, Queue<string[]>> Expected = new Dictionary<string, Queue<string[]>>();
    static int checks, failures, known;

    static string Result(Func<object> f)
    {
        try
        {
            object o = f();
            Array a = o as Array;
            return a != null ? "[" + a.Length + "]" : o == null ? "null" : o.ToString();
        }
        catch (TargetInvocationException e) { return "INVOKE " + e.InnerException.GetType().Name; }
        catch (Exception e) { return e.GetType().Name; }
    }

    static bool IsKnown(string name, string value)
    {
        for (int i = 0; i < Known.GetLength(0); i++)
            if ((Known[i, 0] == "" || Known[i, 0] == name) && value.StartsWith(Known[i, 1]))
                return true;
        return false;
    }

    static void Check(string name, params object[] values)
    {
        Queue<string[]> queue;
        if (!Expected.TryGetValue(name, out queue))
        {
            if (OnlyMono.Contains(name.Split(' ', '.')[0])) { known++; return; }
            checks++; failures++;
            Console.WriteLine("FAIL " + name + ": not there on Windows 11");
            return;
        }
        string[] expected = queue.Dequeue();
        if (queue.Count == 0)
            Expected.Remove(name);
        for (int i = 0; i < Math.Max(expected.Length, values.Length); i++)
        {
            string want = i < expected.Length ? expected[i].Replace("PrivateScope", "ReuseSlot") : "nothing";
            string got = i < values.Length ? values[i].ToString().Replace("PrivateScope", "ReuseSlot") : "nothing";
            if (want != got && IsKnown(name, want)) { known++; continue; }
            checks++;
            if (want == got) continue;
            failures++;
            Console.WriteLine("FAIL " + name + ": expected " + want + ", got " + got);
        }
    }

    static void CheckMember(Type type, MemberInfo member)
    {
        var v = new List<object>
        {
            member.MemberType,
            "IsDefined " + Result(() => member.IsDefined(typeof(ObsoleteAttribute), false)),
            "inherit " + Result(() => member.IsDefined(typeof(ObsoleteAttribute), true)),
            "Attribute.IsDefined " + Result(() => Attribute.IsDefined(member, typeof(ObsoleteAttribute))),
            "labels " + Result(() => member.GetCustomAttributes(false)),
            "obsolete " + Result(() => member.GetCustomAttributes(typeof(ObsoleteAttribute), false)),
            "data " + Result(() => member.GetCustomAttributesData().Count),
        };
        var b = member as MethodBase;
        if (b != null)
        {
            v.Add("attributes " + Result(() => b.Attributes));
            v.Add("flags " + Result(() => b.GetMethodImplementationFlags()));
            v.Add("convention " + Result(() => b.CallingConvention));
            v.Add("generic " + Result(() => b.IsGenericMethod));
            v.Add("parameters " + Result(() => b.GetParameters()));
            v.Add("handle " + Result(() => b.MethodHandle.Value != IntPtr.Zero));
            v.Add("declaring " + Result(() => b.DeclaringType));
            v.Add("equals " + Result(() => b.Equals(b)));
        }
        var m = member as MethodInfo;
        if (m != null)
        {
            v.Add("return " + Result(() => m.ReturnType));
            v.Add("return parameter " + Result(() => m.ReturnParameter));
            v.Add("base " + Result(() => m.GetBaseDefinition() != null));
            v.Add("text " + Result(() => m.ToString() != ""));
            v.Add("arguments " + Result(() => m.GetGenericArguments()));
            v.Add("definition " + Result(() => m.IsGenericMethodDefinition));
            v.Add("made " + Result(() => m.MakeGenericMethod(typeof(int)).IsGenericMethod));
            v.Add("call " + Result(() =>
            {
                object target = m.IsStatic || type.IsValueType ? null : Activator.CreateInstance(type, true);
                bool native = m.GetCustomAttributes(typeof(DllImportAttribute), false).Length > 0;
                m.Invoke(target, native ? new object[] { null } : new object[9]);
                return "done";
            }));
            v.Add("delegate " + Result(() => Delegate.CreateDelegate(typeof(Action<object>), m, false) != null));
        }
        var p = member as PropertyInfo;
        if (p != null)
        {
            v.Add("attributes " + Result(() => p.Attributes));
            v.Add("accessors " + Result(() => p.GetAccessors(true)));
            v.Add("getter " + Result(() => p.GetGetMethod(true) != null));
            v.Add("setter " + Result(() => p.GetSetMethod(true) != null));
            v.Add("read " + Result(() => p.CanRead));
            v.Add("write " + Result(() => p.CanWrite));
            v.Add("index " + Result(() => p.GetIndexParameters()));
            v.Add("type " + Result(() => p.PropertyType));
        }
        var f = member as FieldInfo;
        if (f != null)
        {
            v.Add("attributes " + Result(() => f.Attributes));
            v.Add("type " + Result(() => f.FieldType));
        }
        var e = member as EventInfo;
        if (e != null)
        {
            v.Add("add " + Result(() => e.GetAddMethod(true) != null));
            v.Add("handler " + Result(() => e.EventHandlerType));
        }
        Check(type.FullName + "." + member.Name, v.ToArray());
    }

    static void CheckType(Type x)
    {
        Check(x.FullName,
            "attributes " + Result(() => x.Attributes),
            "base " + Result(() => x.BaseType),
            "interfaces " + Result(() => x.GetInterfaces()),
            "IsDefined " + Result(() => x.IsDefined(typeof(ObsoleteAttribute), false)),
            "labels " + Result(() => x.GetCustomAttributes(false)),
            "data " + Result(() => x.GetCustomAttributesData().Count),
            "methods " + Result(() => x.GetMethods(All)),
            "properties " + Result(() => x.GetProperties(All)),
            "fields " + Result(() => x.GetFields(All)),
            "events " + Result(() => x.GetEvents(All)),
            "constructors " + Result(() => x.GetConstructors(All)),
            "members " + Result(() => x.GetMembers(All)),
            "GetMethod " + Result(() => x.GetMethod("Plain")),
            "nested " + Result(() => x.GetNestedTypes(All)));
        Check(x.FullName + " create",
            Result(() => Activator.CreateInstance(x, true)),
            Result(() => x.GetMethod("Plain").Invoke(Activator.CreateInstance(x, true), null)));

        var members = new List<MemberInfo>();
        foreach (var get in new Func<MemberInfo[]>[] { () => x.GetMethods(All), () => x.GetConstructors(All), () => x.GetProperties(All), () => x.GetFields(All), () => x.GetEvents(All) })
        {
            try { members.AddRange(get()); }
            catch (Exception) { }
        }
        foreach (MemberInfo member in members.OrderBy(y => y.MetadataToken))
            CheckMember(x, member);
    }

    static int Main()
    {
        string folder = AppDomain.CurrentDomain.BaseDirectory;
        foreach (string line in File.ReadAllLines(Path.Combine(folder, "unresolvedtypes-windows11.txt")))
        {
            string[] parts = line.Split(new[] { " | " }, StringSplitOptions.None);
            Queue<string[]> queue;
            if (!Expected.TryGetValue(parts[0], out queue))
                Expected.Add(parts[0], queue = new Queue<string[]>());
            queue.Enqueue(parts.Skip(1).ToArray());
        }

        Assembly user = Assembly.LoadFrom(Path.Combine(folder, "user.dll"));
        Type[] types;
        try
        {
            types = user.GetTypes();
            Check("GetTypes", types.Length);
        }
        catch (ReflectionTypeLoadException e)
        {
            types = e.Types.Where(x => x != null).ToArray();
            Check("GetTypes", "ReflectionTypeLoadException", e.Types.Length, e.Types.Count(x => x == null), e.LoaderExceptions.Length);
        }
        foreach (string name in new[] { "Derives", "ImplementsGone" })
            Check("GetType " + name, Result(() => user.GetType(name, true)));
        foreach (Type type in types.OrderBy(y => y.FullName, StringComparer.Ordinal))
            CheckType(type);
        foreach (string name in Expected.Keys)
        {
            checks++; failures++;
            Console.WriteLine("FAIL " + name + ": missing");
        }
        Console.WriteLine("unresolvedtypes {0}: {1} checks, {2} failures, {3} known differences", IntPtr.Size * 8, checks, failures, known);
        return failures;
    }
}
