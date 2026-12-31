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
| `mono-runtime-clear-last-error.patch` | A native call with `SetLastError = true` could return an old error number. The Windows SDK setup stopped with exit code 2000. | The setup gets past this point. **It is open whether the fault is in Mono or in LiberNT.** |
| `mono-runtime-type-interop-casts.patch` | Embedded copies of an interop type were equal only when method signatures were compared. Now casts, interface calls, delegates and array stores accept them too. Visual Studio crashed when it opened a C++ file. | `tests/typeequivalence-*.cs`: 12 failures before, 1 after (`Type.IsEquivalentTo`, not implemented), x64 and x86. |
| `mono-runtime-safearray-element-type.patch` | `SafeArrayUserDefinedSubType` was ignored, so an array arrived as `Object[]`. Visual Studio hung in an endless loop. | `tests/safearrayelement.cs`: the first version had 6 failures in 9 checks before; the final one has 0 in 11 after, x64 and x86. |

`build_runtime.sh` applies all `mono-runtime-*.patch` files in alphabetical order. The type equivalence of `mono-runtime-type-equivalence.patch` has to come before `mono-runtime-type-interop-casts.patch`.

## Result in a LiberNT virtual machine (amd64)

- The setup installs the core editor and the C++ desktop tools. This also needs the ICU and PowerShell 7 add-ons of LiberNT.
- Visual Studio starts. A C++ file opens, and one typed line was saved to disk. The last run was about 4 minutes long.
- Opening a C++ project crashes Visual Studio.

## Open and unproven

- **C++ project crash.** It happens in the call `IVCOnLoadAddFiles.AddItems`, which passes `object[]` as a native list of `IDispatch` pointers. Mono probably does not convert the elements to COM pointers (`emit_marshal_array_ilgen`, `MARSHAL_ACTION_CONV_IN`). This was read from the crash details and the source. No test proves it, and there is no patch.
- **IntelliSense.** The helper program VCPkgSrv.exe crashed twice in one run. The cause is unknown.
- **Windows 11.** None of the added tests was run on Windows 11 with .NET Framework.
- Building and running a project inside Visual Studio was not reached.
- Mono's own test suite was not run.

## How the tested build differed

The binaries used for these results did not come from an unchanged run of the scripts:

- The build ran in a Debian bookworm folder (chroot) instead of Docker.
- `build_assemblies.sh` takes the first Mono.Cecil it finds; the tested build used the newest one.
- The ARM64 runtime and MSI were not built.
- System.Xml.Linq was built by hand with the same make command that `build_assemblies.sh` now has. The extended scripts were not run from start to end. The patched runtime source was compared and is the same as the tested one.

## Building the added tests

They need the C# compiler of .NET Framework 4, because mcs does not embed interop types.

```
csc -target:library -out:pia.dll typeequivalence-interop.cs
csc -target:library -r:pia.dll -out:impl.dll typeequivalence-provider.cs
csc -platform:x64 -link:pia.dll -r:impl.dll -out:typeequivalence.exe typeequivalence-user.cs
csc -platform:x64 safearrayelement.cs
```

Use `-platform:x86` for the 32-bit runs. Each program prints its number of failures and returns it.
