/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test native exceptions that leave a native function called from managed code
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

using System;
using System.Runtime.InteropServices;

static class NativeException
{
    const uint CppException = 0xe06d7363;
    const uint CustomException = 0xe0001234;

    [DllImport("kernel32.dll")]
    static extern void RaiseException(uint code, uint flags, uint count, IntPtr arguments);

    [UnmanagedFunctionPointer(CallingConvention.Winapi)]
    delegate bool LocaleCallback(IntPtr name, uint flags, IntPtr parameter);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern bool EnumSystemLocalesEx(LocaleCallback callback, uint flags, IntPtr parameter, IntPtr reserved);

    static int checks;
    static int failures;
    static int inner;
    static int outer;

    static void Check(bool condition, string text)
    {
        checks++;
        if (!condition)
            failures++;
        Console.WriteLine("{0}: {1}", condition ? "ok" : "FAILED", text);
    }

    static void RaiseWithFinally(uint code)
    {
        try
        {
            RaiseException(code, 0, 0, IntPtr.Zero);
        }
        finally
        {
            inner++;
        }
    }

    static void Direct(string name, uint code)
    {
        Exception caught = null;

        inner = 0;
        try
        {
            RaiseWithFinally(code);
        }
        catch (Exception exception)
        {
            caught = exception;
        }
        Check(caught != null && caught.GetType() == typeof(SEHException), name + " is caught as SEHException, got " + (caught == null ? "nothing" : caught.GetType().Name));
        Check(caught != null && Marshal.GetHRForException(caught) == unchecked((int)0x80004005), name + " has the result E_FAIL");
        Check(inner == 1, name + " runs the finally block once, ran " + inner);
    }

    static bool Callback(IntPtr name, uint flags, IntPtr parameter)
    {
        try
        {
            RaiseWithFinally(CppException);
        }
        finally
        {
            outer++;
        }
        return false;
    }

    static void ThroughCallback()
    {
        LocaleCallback callback = Callback;
        Exception caught = null;

        inner = 0;
        outer = 0;
        try
        {
            EnumSystemLocalesEx(callback, 0, IntPtr.Zero, IntPtr.Zero);
        }
        catch (Exception exception)
        {
            caught = exception;
        }
        GC.KeepAlive(callback);
        Check(caught is SEHException, "an exception that crosses a callback is caught as SEHException, got " + (caught == null ? "nothing" : caught.GetType().Name));
        Check(inner == 1 && outer == 1, "both finally blocks in the callback run once, ran " + inner + " and " + outer);
    }

    static void Repeated()
    {
        int caught = 0;

        inner = 0;
        for (int i = 0; i < 100; i++)
        {
            try
            {
                RaiseWithFinally(i % 2 == 0 ? CppException : CustomException);
            }
            catch (SEHException)
            {
                caught++;
            }
        }
        Check(caught == 100 && inner == 100, "100 exceptions in a row are caught, got " + caught + " and " + inner + " finally blocks");
    }

    static int Main()
    {
        Direct("a C++ exception", CppException);
        Direct("an exception with a code of its own", CustomException);
        ThroughCallback();
        Repeated();
        Console.WriteLine("{0} checks, {1} failures", checks, failures);
        return failures;
    }
}
