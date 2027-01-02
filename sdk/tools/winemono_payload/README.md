<!--
PROJECT:     LiberNT Wine Mono payload
LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
PURPOSE:     Describe the Wine Mono changes made for Visual Studio 2026
COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
-->
# Wine Mono payload with changes for Visual Studio 2026

This folder builds a modified Wine Mono 11.3.0 for LiberNT. The scripts, the first 41 patches and most tests are by Ahmed ARIF; the Windows Runtime part is by Eitan Hadar. They were removed from master in 0dd7fa1c12c and are restored here unchanged. The files in the table below were added for Visual Studio Community 2026.

This is an experiment. It is not a finished port, and Visual Studio does not fully work with it.

`winemono_payload.py` builds the MSI. Each patch has the licence of the files it changes.

## The added patches

| Patch | What it fixes | Tested |
|---|---|---|
| `mono-runtime-guid-public-methods.patch` | Mono also used non-public methods to compute the GUID of an interface without a Guid attribute. A Visual Studio service was not found, and Visual Studio stopped at start. | No small test. One GUID was compared with the one Visual Studio registers. |
| `mono-linq-type-descriptors.patch`, `corefx-linq-type-descriptors.patch` | XElement and XAttribute had no type descriptors, so WPF could not bind to XML. The main window crashed soon after it opened. | No small test. The main window opens with it. |
| `mono-runtime-type-interop-casts.patch` | Embedded copies of an interop type were equal only when method signatures were compared. Now casts, interface calls, delegates and array stores accept them too. Visual Studio crashed when it opened a C++ file. | `tests/typeequivalence-*.cs`: 12 failures before, 1 after (`Type.IsEquivalentTo`, see `mono-runtime-type-is-equivalent.patch`), x64 and x86. |
| `mono-runtime-safearray-element-type.patch` | `SafeArrayUserDefinedSubType` was ignored, so an array arrived as `Object[]`. Visual Studio hung in an endless loop. | `tests/safearrayelement.cs`: the first version had 6 failures in 9 checks before; the final one has 0 in 11 after, x64 and x86. |
| `mono-runtime-wrapper-com-lists.patch` | A list of COM objects (`object[]` or an interface array as `LPArray`) was written with the wrong element layout or was not converted. `object[]` as `IDispatch` arrived as VARIANTs, and Visual Studio crashed when it opened a C++ project. | `tests/comlistarray.cs`, 27 checks run one by one. Before: 17 failed or crashed on x64, and 18 of the 26 recorded on x86. After: 0 on both. |
| `mono-enumvariant-marshaler.patch` | `EnumeratorToEnumVariantMarshaler` could not pass a .NET enumerator to native code. Visual Studio could not read the configurations of a C++ project. | `tests/enumvariant.cs`: 9 failures in 9 checks before, 0 after, x64 and x86. |
| `mono-runtime-rcw-use-after-release.patch` | Using a COM object after `Marshal.ReleaseComObject` ended the whole program. Now it throws `InvalidComObjectException`. Visual Studio closed when a build started. | `tests/rcwreleased.cs`, 5 checks: before, 2 failed and 1 ended the program; after, 0, x64 and x86. |
| `mono-console-invalid-handles.patch` | `System.Console` threw in a process started with invalid standard handles. MSBuild stopped at its start, and Visual Studio waited forever for the build. | `tests/consolehandles.cs`: 5 failures in 5 checks before, 0 after, x64 and x86. The part with null handles is skipped, because LiberNT gives the process other handles. |
| `mono-guaranteed-cleanup.patch` | `RuntimeHelpers.ExecuteCodeWithGuaranteedCleanup` was empty, so `NamedPipeServerStream.RunAsClient` ran nothing. MSBuild could not check who connects to its second process, and every build that needs one failed. | `tests/guaranteedcleanup.cs`: 5 failures in 5 checks before, 0 after, x64 and x86. |
| `mono-runtime-wrapper-object-aggregation.patch`, `mono-aggregation.patch` | `Marshal.CreateAggregatedObject` was not implemented, so `DTE.Solution` failed and Visual Studio could not find the project to start. The two patches need each other. | `tests/aggregate.cs`, 16 checks with the results of Windows 11: 0 failures, x64 and x86. Without the patches an earlier version failed all its 11 checks. |
| `mono-runtime-wrapper-safearray-field.patch` | A structure with a `SAFEARRAY` field stopped the whole program when it was passed to native code, and could not be read back. Visual Studio closed while it loaded a C++ project. | `tests/safearrayfield.cs`, 12 checks run one by one. Before: 12 failed or stopped. After: 0, x64 and x86. |
| `mono-runtime-wrapper-safearray-null-entries.patch` | A null entry in a `SAFEARRAY` of strings, interfaces or VARIANTs stopped the whole program, and so did every other error during the conversion. | `tests/safearrayentries.cs`, 5 checks run one by one. Before: 5 stopped. After: 0, x64 and x86. |
| `mono-runtime-assembly-load-event.patch` | The `AssemblyLoad` event ran while the thread held the class loader lock. Visual Studio's handler waits for another thread that needs this lock, so Visual Studio hung after it opened a source file. | `tests/assemblyload.cs`, 5 checks: 1 failure before, 0 after, x64 and x86. |
| `mono-runtime-wrapper-state-lock.patch` | Two threads could change the state of one COM wrapper at the same time: an object could get two wrappers, or a wrapper in use could lose its object. | `tests/ccwlock.sh <cominterop.c>` forces the order of the threads on the build machine, its first 6 checks: 3 failures before, 0 after. `tests/ccwthreads.cs` uses real threads and depends on timing. |
| `mono-runtime-wrapper-target-lock.patch` | AddRef and Release exchange the handle that leads from a COM wrapper to its object. A call from native code read the handle, and another thread freed it before the call followed it. Visual Studio crashed this way at its first start. The handle is now read and followed in one step. A call through a wrapper whose object is gone returns `E_POINTER`, before it ended the program. | `tests/ccwlock.sh <cominterop.c>`, 13 checks: 5 failures before, 0 after. `tests/ccwcollected.cs`, 6 checks: the program ended before, 0 failures after, x64 and x86. Deliberate difference: on Windows 11 the test program ends at the first such call, so .NET promises no return value; Mono returns the error instead. |
| `mono-runtime-type-object-hash.patch` | The table of `System.Type` objects sorted classes by their bare name, and the C# compiler names thousands of classes `<>c`. In the table of a first start of Visual Studio with 152,994 types one lookup took 312 comparisons on average, now 4. Other threads that load classes wait during a lookup. Classes that are built at run time still use only the name, because they can change. | `tests/typetable.sh <mono/metadata>` counts the comparisons for 4,000 classes with one name: 8,002,000 before, 6,747 after; 5 checks, 1 failure before, 0 after. `tests/typeobjects.cs`, 25 checks that equal types share one object and copied COM interfaces do not: 0 failures before and after, and on Windows 11, x64 and x86. |
| `mono-runtime-wrapper-value-array.patch` | A `bool[]` or `char[]` that native code passes to .NET threw an exception. The status bar of Visual Studio does this once a second. | `tests/primitivearrays.cs`, 30 checks with the results of Windows 11: 30 failures before, 0 after, x64 and x86. |
| `mono-runtime-wrapper-without-assert.patch` | Three signatures that Mono cannot marshal ended the whole program. They now throw `MarshalDirectiveException`: a method for native code that returns an array other than `string[]`, an `[Out]` SAFEARRAY that is not `ref` or `out`, and a custom marshaler on a number. | `tests/unsupported.cs`, 6 checks with the results of Windows 11: 5 failures before, 0 after, x64 and x86. Three known differences are marked `todo`: Windows 11 accepts the `[Out]` SAFEARRAY, and it gives a `decimal` marked as `Currency` in a structure 8 bytes. |
| `mono-thread-eager-cleanup.patch` | `Thread.DisableComObjectEagerCleanup` threw an exception in Visual Studio's clean-up of COM objects. Mono never cleans up early when a thread ends, so there is nothing to switch off. | `tests/threadcleanup.cs`, 4 checks: 4 failures before, 0 after, x64 and x86. |
| `mono-runtime-rcw-identity.patch`, `mono-rcw-identity.patch` | One COM object could get two .NET wrappers: the clean-up of an old wrapper removed the table entry of a newer one, and two threads could make a wrapper at the same time. Visual Studio did not recognise its own project then, and the start button worked only once. | `tests/rcwidentity.cs`, 10 checks with the results of Windows 11: 3 failures before, 0 after, x64 and x86. |
| `mono-runtime-wrapper-equivalent-interface.patch` | Native code that got a .NET object through an embedded copy of an interface called functions that the COM table did not have, because the table was built from the copy and the copy leaves out unused methods. The table now comes from the interface that the class implements. Visual Studio crashed inside a COM call when a debug run started, and the editor tab was lost. | `tests/typeequivalence-*.cs`, six more checks with the results of Windows 11: 6 failures before, 0 after, x64 and x86. |
| `mono-runtime-wrapper-struct-variant-owner.patch` | Mono freed a VARIANT inside a structure, class or array while it read it, also when it belonged to the native caller, who then freed it again. VARIANTs that Mono made itself were not freed. Visual Studio closed when a debug run started. | `tests/variantfield.cs`, 30 checks with the results of Windows 11: 15 failures before, 0 after, x64 and x86. |
| `mono-runtime-wrapper-text-copies.patch` | For `out` and `ref` strings, string fields and string arrays native code got a pointer into the managed string instead of a copy that it may change, keep or free. Visual Studio closed at the first typed letter. | `tests/stringowner.cs`, 31 checks with the results of Windows 11: before, 2 failures and then the program ends with a damaged heap; 0 failures after, x64 and x86. |
| `mono-runtime-written-by-callbacks.patch` | Values that .NET code writes into the memory of a native caller, and `ref` parameters. Mono took `[In]` and `[Out]` from the called method instead of the delegate, and reused the conversion of another delegate type. It did not free a string, structure or class that it replaced. It lost the third `[In, Out]` class argument. `[Out]` on a number or a string ended the program. New COM objects and arrays passed by `ref` were not taken over, `[In, Out] ref` gave null, and an interface without `[InterfaceType]` was read as a class. `ref` classes used stack memory that native code may free. | `tests/callbackmarshal.cs`, 31 checks without Currency: 22 failures before, and 2 more checks ended the program. `tests/references.cs`, 92 checks: 8 failures before, then the program crashes. 0 after in both. With the results of Windows 11, x64 and x86. |
| `mono-runtime-written-currency.patch` | `decimal` with `UnmanagedType.Currency` was passed as a 16-byte decimal. Native code expects a 64-bit number of ten-thousandths. | `tests/callbackmarshal.cs`, 17 Currency checks with the results of Windows 11: 15 failures before, 0 after, x64 and x86. |
| `mono-runtime-type-is-equivalent.patch`, `mono-type-is-equivalent.patch` | `Type.IsEquivalentTo` was always false for two copies of an interop type. It is now true for them and for arrays of them, and false for generic types over them. | `tests/typeequivalence-*.cs`, three more checks with the results of Windows 11: 2 failures before, 0 after, x64 and x86. |
| `mono-runtime-written-fields.patch`, `mono-variant-clear-byref.patch` | Structure fields, and values that replace older ones. A null array or class field left old bytes in native memory. An array longer than its field was written past the field. Interface fields had no reference of their own. A value that .NET code replaced was freed too early or not at all. `ref` arrays without a size ended the program. | `tests/structureowner.cs`, 108 checks with the results of Windows 11: 38 failures and then a crash before, 0 failures after, x64 and x86. |
| `mono-runtime-written-objects.patch` | Every visible object was offered to native code as `IDispatch`. Objects whose default interface derives from `IUnknown` only, and generic ones, are not. | `tests/variantobject.cs`, 23 checks with the results of Windows 11: 4 failures before, 0 failures after, x64 and x86. |
| `mono-runtime-type-unresolved.patch`, `mono-method-flags.patch` | Classes that mention a class of a missing library. Questions about their methods crashed the program or threw, also for harmless ones like `IsDefined`. A class with a field of a missing class could not be loaded at all. Visual Studio hit this about 90 times while it read its parts. | `tests/unresolvedtypes*`, compared with the results of Windows 11: it crashes before, 0 failures after, x64 and x86. The test names the known differences. |
| `mono-runtime-written-equivalence-unload.patch` | The table of equivalent types kept classes of libraries that were unloaded with their application domain. | `tests/typeequivalence-unload.cs`, 6 checks that pass on Windows 11: it ends with a failed assertion before, 0 failures after, x64 and x86. |
| `mono-runtime-error-number-kept.patch`, `mono-last-error-result.patch` | Compiling a method or loading a library changed the last error number that the program sees. `Marshal.GetHRForLastWin32Error` was not implemented. This replaces the patch that cleared the number before each call, which Windows 11 does not do. | `tests/errornumber.cs`, 28 checks with the results of Windows 11: 5 failures before, 0 failures after, x64 and x86. |
| `mono-runtime-written-once-per-method.patch` | Mono compiled the code through which native callers reach a .NET object again for each object. 1,000 objects of one class took more than 3 seconds and 4 to 7 MB. The code is now made once for each method. Visual Studio needed minutes to open a folder. | `tests/ccwcode.cs`, 63 checks with the results of Windows 11, also with several threads and application domains: 3 failures before, 0 after, x64 and x86. 1,000 objects take about 0.12 seconds. |
| `mono-runtime-written-values-equivalent.patch` | Structures, enumerations and delegates of an interop library were not equal to their embedded copies. Calls failed with a `MissingMethodException`, casts and unboxing with an `InvalidCastException`. Visual Studio showed no files in an opened folder. | `tests/equivalentvalues-*.cs`, 60 checks with the results of Windows 11: 44 failures before, 0 after, x64 and x86. |
| `mono-runtime-environment-empty-values.patch` | `Environment.GetEnvironmentVariables` could return null for a variable with an empty value. The Terminal part of Visual Studio stops on that null value. | `tests/emptyvariable.cs`, 16 checks; 3 failures before, 0 after; Windows 11: 0 |

`build_runtime.sh` applies all `mono-runtime-*.patch` files in alphabetical order. The type equivalence of `mono-runtime-type-equivalence.patch` has to come before `mono-runtime-type-interop-casts.patch`. `mono-runtime-wrapper-com-lists.patch` changes code of `mono-runtime-managed-interface-array.patch`. It, `mono-runtime-wrapper-object-aggregation.patch`, `mono-runtime-wrapper-safearray-field.patch` and `mono-runtime-wrapper-safearray-null-entries.patch` have to come after it, in this order. `mono-runtime-written-by-callbacks.patch` and `mono-runtime-written-currency.patch` change code of several `wrapper` patches and come after all of them. The patches that start with `mono-runtime-written-` after them build on both.

## Result in a LiberNT virtual machine (amd64)

- The setup installs the core editor and the C++ desktop tools. This also needs the ICU and PowerShell 7 add-ons of LiberNT.
- Visual Studio starts. A C++ file opens, and one typed line was saved to disk. The last run was about 4 minutes long.
- A C++ project opens, its source file can be edited and saved, and the project builds inside Visual Studio ("Build succeeded"). The built program runs from the command line.

## Open and unproven

- **Lists of COM objects.** Lists passed by reference and arrays of classes are unchanged and were not tested.
- **IntelliSense.** The helper program VCPkgSrv.exe crashed in cpfe.dll each time a project loaded. Since LiberNT's .NET host starts the runtime version that a program asks for, it stays alive.
- **Windows 11.** Only the tests that the table names "with the results of Windows 11" were compared with .NET Framework there.
- **Native errors.** Windows 11 turns a native `RaiseException` or C++ exception into an `SEHException` that .NET code can catch. Mono does not: no `catch` or `finally` runs and the program ends. `tests/nativeexception.cs` has 9 checks that pass on Windows 11. Here the program ends at the first one, x64 and x86. A fix needs unwind handlers in all compiled code on x64 and exception records on x86, in the JIT itself. It was left out because Visual Studio did not need it in the runs so far, and a mistake there would affect every .NET program.
- **One crash.** Visual Studio crashed once after Ctrl+F5, when Mono released a COM object that was no longer valid. That was before `mono-runtime-wrapper-object-aggregation.patch`. It was not seen again, but the cause is unknown.
- Opening a folder was not tested.
- **`ref` classes set to null by native code.** .NET code gets null. Windows 11 fails there itself, so there is nothing to compare with.
- **A name next to a price that does not fit.** When .NET code returns a structure with a number that is too large for Currency, Windows 11 returns null for a text field before it. Mono returns the new text. Both return the same error.
- **Fields of a missing class** are treated as `object`. `Marshal` does not refuse such a class as Windows 11 does. This was not tested.
- **Shared code for native callers.** A derived class and another class that inherits the same method share one piece of code in Mono. Windows 11 shares it for the derived class only. A library that is unloaded without its application domain was not tested.
- **Arrays of Currency** are not converted and were not tested.
- Mono's own test suite was not run.

## How the tested build differed

The binaries used for these results did not come from an unchanged run of the scripts:

- The build ran in a Debian bookworm folder (chroot) instead of Docker.
- `build_assemblies.sh` takes the first Mono.Cecil it finds; the tested build used the newest one.
- The ARM64 runtime and MSI were not built.
- System.Xml.Linq, CustomMarshalers and mscorlib were built by hand with the same commands that `build_assemblies.sh` now has. The extended scripts were not run from start to end. The patched runtime source was compared and is the same as the tested one.

## Building the added tests

They need the C# compiler of .NET Framework 4, because mcs does not embed interop types.

```
csc -target:library -out:pia.dll typeequivalence-interop.cs
csc -target:library -r:pia.dll -out:impl.dll typeequivalence-provider.cs
csc -platform:x64 -link:pia.dll -r:impl.dll -out:typeequivalence.exe typeequivalence-user.cs
csc -platform:x64 safearrayelement.cs
csc -platform:x64 comlistarray.cs
csc -platform:x64 safearrayfield.cs
csc -platform:x64 safearrayentries.cs
csc -t:library assemblyload-library.cs
csc -platform:x64 -r:assemblyload-library.dll assemblyload.cs
csc -platform:x64 ccwthreads.cs
csc -platform:x64 primitivearrays.cs
csc -platform:x64 threadcleanup.cs
csc -platform:x64 unsupported.cs
csc -platform:x64 -r:CustomMarshalers.dll enumvariant.cs
csc -platform:x64 rcwreleased.cs
csc -platform:x64 consolehandles.cs
csc -platform:x64 -r:System.Core.dll guaranteedcleanup.cs
csc -platform:x64 aggregate.cs
csc -platform:x64 rcwidentity.cs
csc -platform:x64 variantfield.cs
csc -platform:x64 stringowner.cs
csc -platform:x64 callbackmarshal.cs
csc -platform:x64 references.cs
csc -platform:x64 nativeexception.cs
csc -platform:x64 structureowner.cs
csc -platform:x64 variantobject.cs
csc -target:library -out:missing.dll unresolvedtypes-missing.cs
csc -target:library -r:missing.dll -out:present.dll unresolvedtypes-present.cs
csc -target:library -r:missing.dll -r:present.dll -out:user.dll unresolvedtypes-user.cs
csc -platform:x64 -r:System.Core.dll unresolvedtypes.cs
csc -platform:x64 typeequivalence-unload.cs
csc -target:library errornumber-library.cs
csc -platform:x64 -r:errornumber-library.dll errornumber.cs
csc -platform:x64 -r:System.Core.dll ccwcode.cs
csc -platform:x64 emptyvariable.cs
csc -target:library -out:tv.dll equivalentvalues-interop.cs
csc -target:library -define:CHANGED -out:changed\tv.dll equivalentvalues-interop.cs
csc -target:library -r:tv.dll -out:tvlib.dll equivalentvalues-provider.cs
csc -platform:x64 -link:changed\tv.dll -r:tvlib.dll -out:equivalentvalues.exe equivalentvalues-user.cs
```

`unresolvedtypes.exe` runs without `missing.dll` in its folder and reads `unresolvedtypes-windows11.txt`. `typeequivalence-unload.exe typeequivalence.exe` runs that test in six application domains.

Compile `equivalentvalues` with a newer C# compiler (Roslyn 3.9 was used). The one of .NET Framework 4 writes calls that name the original structure, and then the error does not appear. Create the folder `changed` first: its library has structures with other fields. `ccwcode.exe many 1000` measures time and memory.

Use `-platform:x86` for the 32-bit runs. Each program prints its number of failures and returns it.
