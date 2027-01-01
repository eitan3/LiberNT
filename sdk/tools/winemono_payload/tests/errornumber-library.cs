/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Library that the error number test loads
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

public static class FromLibrary { public static int One() { return 1; } }
public class LibraryClass { public static readonly int Ready = System.Environment.TickCount | 1; public virtual int Two() { return 2; } }
public struct LibraryStruct { public int Value; }
