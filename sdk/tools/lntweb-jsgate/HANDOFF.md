# lntweb / mshtml handoff (2026-12-09 13:10 UTC)

Branches on eitan3/LiberNT:
- `feat/mshtml-lntweb`: rebased on fork master 8df6851ac36, VM-confirmed work only.
- `wip/mshtml-lntweb-handoff`: on top of it, everything live at handoff time. It is gated (JS gate passes, 0 regressions) and builds for amd64 and WoW64 i386, but only partly VM-confirmed. Split, confirm and clean before merging into the feature branch.

## Status at handoff

Winetest suites, amd64 VM, 64-bit and WoW64 32-bit:

| Suite | Status |
|---|---|
| activex, misc, htmllocation, protocol, style, xmlhttprequest | 0 failures on 64 and 32 (5,516 checks per arch) |
| htmldoc (32, pre-rebase build) | 27 / 39,770. 25 are a cascade from htmldoc.c:8337 "timed out waiting for iframe completion" (iframe document start too slow in TCG: legacySetup createElement ~40-60 ms per call in the VM, bindingFixup querySelectorAll on childless elements). 1038/1063: window.open never calls INewWindowManager::EvaluateNewWindow and later navigates about:blank through IHlinkFrame::Navigate. The pin TestOpenWindow in DocumentMembers.c fails as expected. The C++ fix in window.cpp was being written; check that it builds and confirm it. |
| events (pre-rebase build) | 64-bit: 13. 32-bit: 8. events.c:4241-4273 (document expando through IDispatchEx, 64-bit only), 3444 (V_VT(uninitialized)=8), 1695/1706/1707/1719 (pagehide/unload order between parent and iframe), 3632/3633 (onbeforeunload), 4891 (unexpected async_xhr_done). DocumentEventsTail.c pins part of this. |
| script (64, rebased build, stopped at about 70 min) | 52 failures before the stop. xhr.js content_types 21, sync_xhr 7 (one is "[iframes 1/2] unexpected order", the cross-iframe postMessage queue), async_xhr 5 (fix protoB_18, see below). dom.js input_selection 13 (selectionStart/End, setSelectionRange), ElementTraversal 3, url 1, iframe 1, iframe_location 1. NEW: a later build hangs at the start of xhr.js mode 9. Prime suspect: the bootstrap.js XMLHttpRequest.open cross-origin throw below mode 10. It compares the rawHref/hostFix-resolved origin to pageUrl.origin; compare new URL(url, base).origin before rawHref instead. Its error 0x80070005 was chosen, not sourced: take it from Wine or the docs. |
| dom | No full list on the rebased build. VM 303 went silent after 18 min (cause unknown). Known fixed: 10391 (confirmed in a VM), svg_node 14637 (applied, not VM-confirmed). |
| mshtml_apitest | 47 files. 0 real failures on the rebased build. DocumentMembers 737/755 are fixed now (10391). DocumentCaller 359 is the MessageOrderPage pin (postMessage queue not landed). |

JS gate (`sdk/tools/lntweb-jsgate`): jstest 135/0, exectest 29/0, events.html 140/0, render pins 0, async_9 0, pin_forin_proxy 0, es5 1781/39. documentmode failures: modes 0, 5, 5_6, 7 and 8 have 36 each; mode 9 has 141; mode 10 has 143; mode 11 and 11-edge have 177 each. Total documentmode + es5 = 857 (5,540 this morning).

## Open items, with notes

1. **documentmode modes 9-11, prototype layout.** Members missing from Wine's mshtml go in `dll/win32/lntweb/ielayout_extra.txt`, a hand-written table (55 entries so far). The Windows SDK mshtml.idl may be used only as a reference for which members exist: never copy or import its text, and the build must never read it. Also left: about 230 members with no compat implementation; extras to lift on HTMLDocument/CharacterData/Attr; tr/td colour merge (ieRetag/ieColorMergeable); collections inherit from Array/Set/Map (linkedom); Element→Node identity.
2. **documentmode modes 0-8, JScript engine bucket** (QuickJS, behind the legacy-mode context flags): window/document instanceof Object, host methods instanceof Function, `__defineGetter__`/`__defineSetter__`, Object.getPrototypeOf error number, func_scope, JSON hidden in mode 7, the error numbers for calling a non-function (0x800a01b6) and for new/instanceof/valueOf on nullDisp. navigator regex `Windows NT [0-9].[0-9]` fails on Windows 11 too (a test bug).
3. **es5 (39):** function scope, RegExp named groups, Number toLocaleString on a wrong this, others; see the gate output.
4. **htmldoc iframe latency:** keep the readyState notifications synchronous (a Windows 11 run showed OnChanged(interactive) arrives after body scripts and before JS readystatechange). Cut UI-thread latency and createElement cost instead. The pin DocumentNotifyOrder exists only in the scratchpad (not in the tree); its Windows 11 result still needs a VM run.
5. **xhr host object (protoB_18):** responseXML `__lntHost` proxy below mode 10 needs getPrototypeOf → null and getOwnPropertyDescriptor through the host. The pin DocumentHostObject.c is in the tree; its failing-first run was never confirmed.
6. **postMessage queue / sync-XHR iframe order:** DocumentCaller MessageOrderPage pin (line 359) is in the tree; the fix is not.
7. **Script time limit:** startup no longer counts against the time limit, and `onmessage` is wired. The test hook LNTWEB_SCRIPT_TICK_LIMIT (env) counts interrupt calls instead of ms, for the deterministic DocumentCaller pin.
8. **window[0]/frames[0]:** fixed and VM-confirmed on 64-bit (DocumentWindowExtras 258/0); 32-bit not run.
9. **To finish:**
   - full i386 and arm64 builds of the whole branch, plus one arm64 VM run;
   - cppcheck on every changed C/C++ file (the litehtml stylesheet.h workaround is cpp_stub.py), including a substr finding in document.cpp;
   - port the JS gate pins into the tree as real tests (mshtml_apitest pages, or a quickjs test);
   - Windows 11 baselines for the new apitests, in a throwaway overlay of a Windows 11 reference VM (none exists on the laptop).

## Building

WSL worktree `~/mshtml-wt`. Build dirs `output-Clang-amd64-debug` and `output-Clang-amd64-debug/_wow64_i386`. Build with `CCACHE_DISABLE=1 ninja -C <dir> lntweb mshtml ieframe mshtml_apitest mshtml_winetest ieframe_apitest`. i386 and arm64 build dirs exist under `output-Clang-i386-debug` and `output-Clang-arm64-debug` in the same worktree.

## Running tests (QEMU only, never on the Windows host)

- `~/mshtmlrun2.sh <id> <tag> <bat>` boots an overlay `~/mshtml<id>.qcow2` of the build's LiberNT.img with a FAT dir `~/mshtmlfat<id>` holding the test binaries and DLLs. It copies the built lntweb/mshtml into the guest with the mshtmlrv/regsvr trick. The log goes to `~/mshtml-<tag>.log` and the serial to `~/vm<id>-serial.log`.
- Environment: `MSHTML_SMP` (forced to 2), `MSHTML_NIC="-nic user,model=e1000"` (user-mode network for winetests), `MSHTML_MEM` (default 3072).
- `~/vmq.sh [--main] <id> <tag> <bat>` queues behind a cap of 8 of our VMs, leaving room for other threads' VMs (w11, d3dvm). Never kill those.
- Bat files `~/mshtml-s-<suite>{64,32}.bat` set WINETEST_DEBUG=2 and WINETEST_REPORT_SUCCESS=1 and run a LIVE watchdog. `~/mshtml-s-light{64,32}.bat` runs the 6 clean suites. `~/mshtml-n-full2.bat` runs the apitests.
- Delete each overlay and FAT dir after the run.

## JS gate

`python3 sdk/tools/lntweb-jsgate/jsgate.py [--accept]`. It expects `~/lntqrun/` to hold `qrun`, `pre3.js` and `gate.base`; copies are next to the script. Build `qrun` from `qrun.c` plus sdk/lib/3rdparty/quickjs (quickjs.c libregexp.c libunicode.c cutils.c dtoa.c, -lm -lpthread). `LNT_SRC` points it at a different source tree. It runs the Wine documentmode/es5/jstest/events pages against the tree's bootstrap.js and linkedom with the native stubs copied from script.cpp, plus every file in `jspins/`. Accept the baseline only when there are 0 new failures; renamed failures must pair 1:1 (pairmap.py).

## Rules

- Every fix needs a deterministic failing-first pin: mshtml_apitest, or a jsgate pin for JS-only behaviour.
- No sleeps or timeouts in tests.
- Wine test sources stay unmodified.
- New files use the GPL-2.0-or-later header.
- No invented constants: every constant needs a Wine or MS-docs source, otherwise INFO_NEEDED.
- Tests run only in QEMU guests.
- No leaked code.
