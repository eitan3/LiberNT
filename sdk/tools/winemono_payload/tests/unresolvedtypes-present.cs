/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Library for the test of missing classes: interfaces that mention missing classes
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

public interface IPresent { void Take(Gone g); Gone Give(); int Plain(); } public interface IOther { int Other(); } public class PresentBase { public virtual Gone Make() { return null; } public virtual int Plain() { return 1; } }
