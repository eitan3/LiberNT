<!--
PROJECT:     LiberNT Wine Mono payload
LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
PURPOSE:     Open points found while making Visual Studio 2026 work
COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
-->
# Open points (working notes, unfinished)

Notes in the order they were written. Some are settled by later patches; nothing here is a finished statement.

## Found on the way

Mono: Variant.GetValue/GetValueAt return null for an unknown VARIANT type; .NET documents InvalidOleVariantTypeException (not worked on).
LiberNT: werfault crashes while it writes the dump of devenv.exe (dbghelp pe_load_native_module, pe_module.c:1191); the dump file stays at 0 bytes.
msenv.dll frees addresses through CoTaskMemFree that are not heap blocks (heap.c "Trying to free an invalid address", callers msenv+0x62a1c1 and +0x1b2c40); source unknown.
Part A, seen in real VS runs (all recordings until 2027-01-01 05:20): 
 - arrays to managed (IVsStatusbarPrivate.SetReadyText, once a second): patch wrapper-value-array, to be confirmed in VS
 - Thread.DisableComObjectEagerCleanup throws PlatformNotSupportedException (VsRcwCleanupPrivate); .NET Framework supports it
 - System.Diagnostics.Eventing.Reader.EventLogReader is missing in System.Core (TypeLoadException, 3 times)
 - Microsoft.Identity.Client.NativeInterop.API: PlatformNotSupportedException at start (sign-in component, sign-in is out of scope)
 - IVsUpdateSolutionEvents4 returns E_NOTIMPL from a listener; VS ignores it (ExIgnore), origin not checked
 - aggregation (CreateAggregatedObject, DTE.Solution): fixed by the aggregation patches
   -> EventLogReader: only asked for after ServiceHub's dotnet helper had crashed (31 times, only in the recording before ICU was installed in the VM). Not needed by a working VS: not fixed, listed as missing class.
Part A, from the source (marshal-ilgen.c, cominterop.c, marshal.c of the patched tree), none of it was hit in any VS recording:
 Raises MarshalDirectiveException (the program can handle it), documented only:
  - array by reference from native to .NET; array that is not LPArray/SAFEARRAY; array without MarshalAs (delegate); SAFEARRAY by reference with [In]
  - object without MarshalAs in a call to native code; delegate by reference [In]; StringBuilder or VARIANT as return value
 ENDS the program (g_assert), worth a fix or a clear note, check with a small test on Windows 11 what is right there:
  - marshal-ilgen.c 3341: .NET method called from native code that RETURNS an array other than string[]
  - cominterop.c MANAGED_CONV_OUT: [Out] SAFEARRAY that is not by reference (g_assert (t->byref))
  - marshal-ilgen.c 4885: custom marshaller on a parameter of a simple type (int and the like)
  - marshal.c 6369: VBByRefStr or Currency inside a structure
- 32-bit .NET: WindowsIdentity.Name fails sometimes (3 of 4 runs of tests/guaranteedcleanup.cs): SafeBuffer.Initialize "number of bytes cannot exceed the virtual address space". Win32.InitializeReferencedDomainsPointer measures from the start of the LsaLookupSids domain list to its last entry, so it needs one block. GUESS, not proven: LiberNT returns separate blocks (RPC), on Windows it is one block. LiberNT fault (advapi32), not Mono; 64-bit only wraps to a huge number and passes.
- Type.IsEquivalentTo is still not implemented in Mono (tests/typeequivalence, 1 failure; Windows 11: 0)
- Speed lead: every TLS handshake in VS opens the whole root store and imports each certificate as PKCS12 first (exception), then as DER (Mono.Btls.MonoBtlsX509LookupWinCrypto.OnGetBySubject -> X509Store.Open). 24258 exceptions in 9 min with the trace on. evidence/pkcs12-flood.log
- Debug layout switch never ends (VS): last ConnectViewToFrame (Diagnostic Tools window, not proven) waits; CLSID 7b40792d-05ff-44c4-9058-f440c71f17d4 and 24e669e1-e90f-4595-a012-b0fd3ccc5c5a not registered, "required update kb/2882822". evidence/debug-switch-calls.log. Workaround to test: Options > Debugging > General > Enable Diagnostic Tools while debugging = off
- Mono: a native (C++/RaiseException) error that leaves a P/Invoke is never turned into SEHException, no catch/finally runs; program dies. Test ready: sf/nativeexception.cs (64+32, expected values from .NET documentation, NOT yet run on Windows 11). On LiberNT with test15: no output, process ends/hangs in crash report. Not the cause of the VS editor fault.
- monohost ExecuteInDefaultAppDomain returns E_INVALIDARG for a class without a namespace (corruntimehost.c, also in plain main); Windows accepts it as documented only by type name: measure first. Seen 2027-01-01 with vs26-work/vo.
- Mono marshal-ilgen.c, class parameter by value with [Out], native to managed: the null check before writing back loads local variable number argnum instead of argument argnum (old code, not changed).
- Mono: [In]/[Out] on a delegate's ref parameter is taken from the called method, not from the delegate. Windows 11 takes the delegate's.
- Native caller's old strings in ref/in-out structures, classes and arrays aren't freed when managed code replaces them (a leak, as before).
- cmd.exe (LiberNT): "cd /d DIR && prog.exe  > file" (any space before >) fails with "Cannot recognize prog.exe  "; seen 2027-01-01, not checked on Windows 11.
variantfield x86 on test24, 2027-01-01 16:10: no output and no exit within 33 s, once; 63 later runs fine. Edge updater task started in the same seconds. Cause unknown.

## Review of the patches

### Independent review of the Mono patches, 2027-01-01 13:39 (claims; verify in source + Windows 11 test before fixing)
1 uninitialised native memory: mono_marshal_alloc not zeroed; null ByValArray (marshal-ilgen.c:887) / nested class (982) skipped by conversion, then CONV_OUT + mono_struct_delete_fields free garbage. Places 6102 (ref class), 6439, 5532, 6510. Also StructureToPtr(false)+DestroyStructure. Test: null ByValArray of struct with string.
2 ref structure 5504 / [In,Out] class 6470: freed fields not nulled, skipped null ByValArray/nested keeps freed pointers -> caller double free.
3 old value freed before a conversion that can throw: cominterop.c:4704 ref SAFEARRAY; 5712 ref string; 5504, 6470; 6439 block visible before filled. Test: decimal.MaxValue as Currency + string.
4 type equivalence tables (custom-attrs.c:2907-2954) not cleaned at image unload (AppDomain unload).
5 COM interface fields in structures: no AddRef/Release ownership (cominterop.c:997, marshal.c:5821). Measure on Windows.
6 ref object (VARIANT) in callbacks: old VARIANT not cleared (marshal-ilgen.c:6604). 
7 clear-last-error patch: docs say .NET Framework does NOT clear before the call; measure on Windows (SetLastError(5), then import with SetLastError=true that does not touch it).
8 Currency ref/out with NULL pointer from native: no null check (5196-5214).
9 ref string[] to native: size 0 -> array empty, copies leak (2753, 2866).
10 wrapper cache key with dynamic methods (marshal.c:4138, 6817). plausible, older.
11 struct return: strings/SAFEARRAY leak; custom marshaler ref null; explicit layout Currency; free-threaded marshaler race; aggregated object window.
### Open folder: VS MEF scan: RuntimeMethodInfo.IsDefined resolves whole signature (get_method_info) -> missing assembly Microsoft.VisualStudio.ProjectSystem.Managed (only .NET workload) throws -> RemoteBuildManager lost -> ProjectServiceExports lost. Test ms/probe; Windows run w32.sh.
### Windows 11 measured 13:47 (w32.txt): 1,2,3,5,6 confirmed. 7: Windows KEEPS the old error (5/5/8 8) -> drop mono-runtime-clear-last-error.patch, find the real cause of Windows SDK setup exit code 2000 (LiberNT API leaves/sets an error?). Classes that implement an interface with a missing type: Windows refuses them too (GetTypes 17 entries, 8 null) -> no fix for VTable setup. String.StartsWith MissingMethod: same on Windows. short ByValArray -> ArgumentException on Windows.

## LiberNT faults



1. BITS does not start again after a stop. `net stop bits`, then `net start bits`: "could not be started", until a restart. The serial log says "failed starting service thread" (`dll/win32/qmgr/service.c`). The original file does the same. Guess: the second `CoInitializeSecurity` in the shared svchost fails.
2. The BITS class object is registered before `jobEvent` exists. Found by reading; no failure seen.
3. `IBackgroundCopyCallback2` {659cdeac-489e-11d9-a9cd-000d56965251} has no proxy; combase logs an error for each job with a notification interface.
4. A download that the server answers with 304 ends as TRANSFERRED with 0 bytes.
5. Finished or suspended jobs of programs that ended stay listed.
6. LiberNT stops with 0x1E in afd.sys, see `afd-stop\README.md`.
7. The C++ helper program of Visual Studio (IntelliSense, VCPkgSrv.exe, 32-bit) crashed twice in one run, 15 seconds apart, after hello.cpp was opened: c0000005, reading 0x0, cpfe.dll+0x4c8448, the same place both times. Mono does not appear in the stack. Cause unknown; it is not shown to be a LiberNT fault. Not compared with Windows 11. Log: WSL `~/vs26mono/evidence/serial-vcpkgsrv.log`.

The crash when a C++ project opens is in `for-ahmed-wine-mono.md`. More things seen in the logs, most of them not examined, are in WSL `~/vs26mono/faults.md`.

## Seen while installing and starting


### Mono or LiberNT, not decided
- WebClient download runs at a constant ~302 KB/s (66 MB in about 4 min). BITS in the same VM: 68.8 MB in 14 s. Cause not looked at.
- setup.exe: "Failed to connect to the pipe" TimeoutException right after the window opens. Only a warning; setup goes on.
### LiberNT leads
- GetFinalPathNameByHandle -> NtQueryInformationFile c0000024 about every 30 s while setup runs. No visible effect.
- FunctionDiscovery PnP provider not present, so VS skips an optional USB component (Win10SDK_IpOverUsb).

- [LiberNT, does not stop the setup] taskschd: ITaskService::Connect with server variant type 9 (VT_DISPATCH) is refused, setup logs "Error 0x80070035: Failed to create scheduled task: BackgroundDownload". Serial: "dll\win32\taskschd\task.c:7153 server variant type 9 is not supported". Seen 2026-12-31 03:47 guest time. Windows 11 behaviour not measured.
- [Mono, does not stop the setup] "Failed to find ngen.exe for architecture X86/X64": Mono has no ngen; the setup only warns.
- [Mono, does not stop the setup] "Initializing `X509Certificate` from native handle is not supported." (WinVerifyTrust itself returned 0), then "Failed to get signer from stream: Unable to decode certificate." then "Test MSI ...\PrecheckTools\Microsoft.VisualStudio.Setup.TestMsi.msi failed validation. We cannot detect if the Windows Installer service is running." 03:47:13-15 guest time.
- [Mono's async socket path; which call below it waits is not known] Slow downloads. Measured in the VM, 300 rounds each on loopback: blocking recv 0.78 ms, poll+recv 0.79, select+recv 0.83, event ping-pong 0.14, BeginReceive/EndReceive 24.9 ms, and 24.5 ms with data already waiting. 3 MB from the host: plain socket 3.6-4.7 MB/s; HttpWebRequest 1339 KB/s with 64 KB reads, 150 KB/s with 4 KB reads. Programs: wk.cs, spd.cs. Not compared with Mono on Windows 11.
- [Mono, STOPPED Visual Studio at start] Type.GUID of an interface without GuidAttribute: mono_generate_v3_guid_for_interface (metadata.c) also hashes methods that are not public; .NET leaves them out. IStorageServiceClientFactory: registered in Microsoft.VisualStudio.Identity.pkgdef as 046c3482-7714-3bc3-b296-2e6a80a06220, Mono gave 1a88335f-ee52-35dd-a7ac-568eace0fdd0. Correction for the VM: test2/mono-runtime-guid-public-methods.patch.
- [Mono, seen, effect unknown] System.Uri.GUID (class): Mono e9419547-47ae-303e-b9db-af51cf8bb5fc, .NET Framework on Windows 11 9bb92499-99ab-3ae5-93d2-0f41f92018d0.
- [LiberNT, WebView2 install helper crashes] 32-bit advapi32 QueryServiceConfig2W -> ScmRelocateTriggerInfo (scm.c:2822) reads 0x8, c0000005 in MicrosoftEdgeUpdate.exe. Guess: the 32-bit side gets the 64-bit layout from the 64-bit service manager.
- [undecided] DevHub.exe killed 3 times, c0000409 at ucrtbase.dll+0xa7f42 (abort/fast fail), during the setup's finishing step.

### Added 2026-12-31 after the main window opened
Mono:
- System.Xml.Linq: XElement/XAttribute have no type descriptors (Elements, Descendants, Attribute, Element). Stopped the VS main window (CrispImage XamlParseException). Corrected in the VM: test2/mono-linq-type-descriptors.patch.
- After a fatal exception the process can hang: mono_thread_info_install_interrupt "previous_token should be INTERRUPT_STATE".
- MarshalDirectiveException: "Marshalling of non-string and non-blittable arrays to managed code is not implemented".
- Thousands of MonoBtlsPkcs12.Import exceptions (failed / missing private key). Effect unknown.
LiberNT:
- esent.dll: database engine not available -> EsentFeatureNotAvailableException, then a fatal NullReferenceException in a background process of VS.
- shellpath.c:7847 "Failed to create directory L\"\"".
- cursoricon GetIconInfo failed (seen in the log, effect unknown).
Undecided:
- class {2a811bb2-303b-48b8-82c2-e029a22c3ef2} not registered.
- "The operation could not be completed. Unspecified error" when hello.cpp opens.
- SourceExplorerPackage does not load (MEF export ProjectServiceExports missing); open folder fails.
Settled:
- DevHub.exe c0000409: .NET aborted with "Cannot get symbol u_strcmp from libicuuc". This VM only had the small built-in icu.dll (29 exports); the full ICU 72.1 (LiberNT second-stage add-on) was not installed. With it copied in, .NET starts. The two later DevHub crashes (e0434352, "VSAPPIDDIR environment variable is not set") came from manual starts without the variables VS passes.
C++ workload:
- Microsoft.VisualCpp.Redist.14 x86 failed (return code 1): its install script runs through powershell.exe, and LiberNT's launcher needs PowerShell 7, which this VM does not have. The x64 runtime was skipped because of it.
- Follow-on: 159 packages were skipped after this failure, among them the compiler (cl.exe), the CRT headers and vcvars64.bat. So the C++ workload needs PowerShell 7 on LiberNT.
PowerShell 7.6.11 and ICU (x64, x86) installed through LiberNT Optional Components in the VM: no errors, both powershell.exe launchers work. The copied ICU files were removed first, so the add-on ICU is in use.
OPEN, Mono or LiberNT (stops the Windows SDK setup; measure on Windows 11: SetLastError(2), IsWow64Process2, GetLastError, native and .NET Framework 4.8 with SetLastError=true; confirm which function winsdksetup calls):
- P/Invoke with SetLastError=true returns a stale error number: Mono does not clear the last error before the call. winsdksetup.exe then throws "Unable to find the specified file" in Microsoft.Bootstrapper.NativeArchitecture.IsRunningUnderWow64, exit code 2000. LiberNT's IsWow64Process2 returns success and the right machine types (native 32/64-bit test). Corrected in the VM: test3/mono-clear-last-error.patch. Source: documented .NET 6+ behaviour; .NET Framework's behaviour was not measured.
- Marshal.GetHRForLastWin32Error is not implemented.

### 2026-12-31, afternoon (C++ tools installed)
LiberNT (seen, not examined unless stated):
- Crash dialog: "Yes" (save dump) leaves a 0-byte file in CrashDumps, dialog hangs or is very slow (devenv.exe.4864.dmp).
- reg.exe: "ERROR: The system was unable to find the specified registry key or value." appears on the console many times in vcvars64.bat; guess: errors go to stdout instead of stderr. Not measured.
- combase.c:3989 stub called many times while devenv starts.
- combase apartment.c: "unrecognised threading model 0 for {72213061-c9bc-40be-a916-a28f5fba091e}".
- msgqueue.c:1427 "Sending to Suspended Thread Msg 7f" after a crash.
Mono or LiberNT, open:
- ResponseTimeListener: unhandled Win32Exception "cannot find the file specified" in Microsoft.VisualStudio.RegDetour.VSRegistryDetouring.StartDetouring; only that helper process ends.
- Microsoft.Identity.Client.NativeInterop.API: PlatformNotSupportedException (sign-in part, not used).
- ManagementException "Invalid namespace" (WMI).
- "field __ImageBase in <Module> should have RVA data, but hasn't" (Mono message, mixed-mode assembly).
- Crash A, hello.cpp in devenv with C++ tools: c0000005 read 0x0, vcpkg.dll+0x3a0bf8, called from TextDocData.RaiseOnLoadCompletedEvent -> IVsTextBufferDataEvents.OnLoadCompleted.
- Crash B, hello.vcxproj in devenv: c0000005 read 0x9, VCProject.dll+0x1216f.

### 2026-12-31, 16:10
- Crash A fixed by mono-type-equivalence-casts.patch, the hang after it by mono-safearray-element-type.patch.
- Crash B: IVCOnLoadAddFiles.AddItems, object[] as LPArray of IDispatch. Read from stack and source, not proven.
- VCPkgSrv.exe crashed twice, cpfe.dll+0x4c8448, cause unknown.
