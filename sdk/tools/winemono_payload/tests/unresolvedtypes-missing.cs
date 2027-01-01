/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Library for the test of missing classes: not there when the test runs
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

public class Gone { } public struct GoneValue { public int A; public long B; } public interface IGone { void X(); } public class GoneAttribute : System.Attribute { } public enum GoneEnum { A }
