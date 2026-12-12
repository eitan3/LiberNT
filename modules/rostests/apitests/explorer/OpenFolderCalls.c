/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests that a thread that opens a folder window still answers COM calls
 * COPYRIGHT:   Copyright 2026 Eitan Hadar
 */

#define COBJMACROS
#include <apitest.h>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

#define WM_CALL_IS_POSTED (WM_APP + 1)

static HANDLE Prepared, Go, Posted, WindowReady;
static HWND CallerWindow;
static IStream *Stream;
static DWORD OpeningThread;
static BOOL Opening, Answered, AnsweredWhileOpening, IgnoresCalls;
static HRESULT CallResult;

static BOOL (WINAPI *RealPostMessageW)(HWND, UINT, WPARAM, LPARAM);
static HANDLE (WINAPI *RealCreateEventW)(LPSECURITY_ATTRIBUTES, BOOL, BOOL, LPCWSTR);
static DWORD (WINAPI *RealMsgWaitForMultipleObjects)(DWORD, const HANDLE *, BOOL, DWORD, DWORD);

static HRESULT STDMETHODCALLTYPE
Object_QueryInterface(IClassFactory *This, REFIID Iid, void **Object)
{
    if (IsEqualIID(Iid, &IID_IUnknown) || IsEqualIID(Iid, &IID_IClassFactory))
    {
        *Object = This;
        return S_OK;
    }
    *Object = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE
Object_AddRef(IClassFactory *This)
{
    return 2;
}

static ULONG STDMETHODCALLTYPE
Object_Release(IClassFactory *This)
{
    return 1;
}

static HRESULT STDMETHODCALLTYPE
Object_CreateInstance(IClassFactory *This, IUnknown *Outer, REFIID Iid, void **Object)
{
    Answered = TRUE;
    AnsweredWhileOpening = Opening && !IgnoresCalls;
    if (WindowReady)
        SetEvent(WindowReady);
    *Object = NULL;
    return CLASS_E_CLASSNOTAVAILABLE;
}

static HRESULT STDMETHODCALLTYPE
Object_LockServer(IClassFactory *This, BOOL Lock)
{
    return S_OK;
}

static IClassFactoryVtbl ObjectVtbl = { Object_QueryInterface, Object_AddRef, Object_Release, Object_CreateInstance,
                                        Object_LockServer };
static IClassFactory Object = { &ObjectVtbl };

static LRESULT CALLBACK
CallerProc(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    if (Message == WM_CALL_IS_POSTED)
    {
        SetEvent(Posted);
        return 0;
    }
    return DefWindowProcW(Window, Message, wParam, lParam);
}

static DWORD WINAPI
CallerThread(PVOID Parameter)
{
    IClassFactory *Proxy = NULL;

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    CallerWindow = CreateWindowExW(0, L"OpenFolderCaller", NULL, WS_POPUP, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    CallResult = CoGetInterfaceAndReleaseStream(Stream, &IID_IClassFactory, (void **)&Proxy);
    SetEvent(Prepared);
    WaitForSingleObject(Go, INFINITE);
    if (Proxy)
    {
        IUnknown *Instance = NULL;

        CallResult = IClassFactory_CreateInstance(Proxy, NULL, &IID_IUnknown, (void **)&Instance);
        IClassFactory_Release(Proxy);
    }
    SetEvent(Posted);
    DestroyWindow(CallerWindow);
    CoUninitialize();
    return 0;
}

static HANDLE WINAPI
HookCreateEventW(LPSECURITY_ATTRIBUTES Attributes, BOOL Manual, BOOL Set, LPCWSTR Name)
{
    HANDLE Event = RealCreateEventW(Attributes, Manual, Set, Name);

    if (Name && GetCurrentThreadId() == OpeningThread && !WindowReady)
        DuplicateHandle(GetCurrentProcess(), Event, GetCurrentProcess(), &WindowReady, EVENT_MODIFY_STATE, FALSE, 0);
    return Event;
}

static BOOL WINAPI
HookPostMessageW(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    DWORD Process;

    if (GetCurrentThreadId() != OpeningThread || !WindowReady || Opening || !lParam)
        return RealPostMessageW(Window, Message, wParam, lParam);
    GetWindowThreadProcessId(Window, &Process);
    SHFreeShared((HANDLE)lParam, Process);
    Opening = TRUE;
    SendNotifyMessageW(CallerWindow, WM_CALL_IS_POSTED, 0, 0);
    SetEvent(Go);
    WaitForSingleObject(Posted, INFINITE);
    return TRUE;
}

static DWORD WINAPI
HookMsgWaitForMultipleObjects(DWORD Count, const HANDLE *Handles, BOOL All, DWORD Timeout, DWORD Mask)
{
    if (GetCurrentThreadId() == OpeningThread && Opening && !(Mask & QS_POSTMESSAGE))
    {
        IgnoresCalls = TRUE;
        SetEvent(WindowReady);
    }
    return RealMsgWaitForMultipleObjects(Count, Handles, All, Timeout, Mask);
}

static BOOL
PatchImport(HMODULE Module, PCSTR Name, PVOID New, PVOID *Old)
{
    PBYTE Base = (PBYTE)Module;
    PIMAGE_NT_HEADERS Headers = (PIMAGE_NT_HEADERS)(Base + ((PIMAGE_DOS_HEADER)Base)->e_lfanew);
    PIMAGE_IMPORT_DESCRIPTOR Import =
        (PIMAGE_IMPORT_DESCRIPTOR)(Base +
                                   Headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);

    for (; Import->Name; Import++)
    {
        PIMAGE_THUNK_DATA Names = (PIMAGE_THUNK_DATA)(Base + Import->OriginalFirstThunk);
        PIMAGE_THUNK_DATA Thunk = (PIMAGE_THUNK_DATA)(Base + Import->FirstThunk);

        for (; Names->u1.AddressOfData; Names++, Thunk++)
        {
            DWORD Protect;

            if (IMAGE_SNAP_BY_ORDINAL(Names->u1.Ordinal) ||
                lstrcmpA((PCSTR)((PIMAGE_IMPORT_BY_NAME)(Base + Names->u1.AddressOfData))->Name, Name))
            {
                continue;
            }
            if (!VirtualProtect(&Thunk->u1.Function, sizeof(PVOID), PAGE_READWRITE, &Protect))
                return FALSE;
            if (Old)
                *Old = (PVOID)Thunk->u1.Function;
            Thunk->u1.Function = (ULONG_PTR)New;
            VirtualProtect(&Thunk->u1.Function, sizeof(PVOID), Protect, &Protect);
            return TRUE;
        }
    }
    return FALSE;
}

START_TEST(OpenFolderCalls)
{
    WNDCLASSW Class = { 0 };
    WCHAR Folder[MAX_PATH];
    SHELLEXECUTEINFOW Execute = { sizeof(Execute), SEE_MASK_INVOKEIDLIST | SEE_MASK_FLAG_NO_UI };
    HMODULE Frame;
    HANDLE Thread;
    DWORD Index;
    BOOL Waits;

    if (!GetShellWindow())
    {
        skip("No shell is running\n");
        return;
    }
    Frame = LoadLibraryW(L"explorerframe.dll");
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    OpeningThread = GetCurrentThreadId();
    Class.lpfnWndProc = CallerProc;
    Class.lpszClassName = L"OpenFolderCaller";
    RegisterClassW(&Class);
    Prepared = CreateEventW(NULL, TRUE, FALSE, NULL);
    Go = CreateEventW(NULL, TRUE, FALSE, NULL);
    Posted = CreateEventW(NULL, TRUE, FALSE, NULL);
    ok(CoMarshalInterThreadInterfaceInStream(&IID_IClassFactory, (IUnknown *)&Object, &Stream) == S_OK,
       "The object could not be marshaled\n");
    Thread = CreateThread(NULL, 0, CallerThread, NULL, 0, NULL);
    CoWaitForMultipleHandles(0, INFINITE, 1, &Prepared, &Index);
    ok(CallResult == S_OK, "The other thread got no proxy: 0x%08lx\n", CallResult);

    Waits = Frame && PatchImport(Frame, "CreateEventW", HookCreateEventW, (PVOID *)&RealCreateEventW) &&
            PatchImport(Frame, "PostMessageW", HookPostMessageW, (PVOID *)&RealPostMessageW);
    if (Waits)
    {
        BOOL Patched = PatchImport(Frame, "MsgWaitForMultipleObjects", HookMsgWaitForMultipleObjects,
                                   (PVOID *)&RealMsgWaitForMultipleObjects);

        GetWindowsDirectoryW(Folder, _countof(Folder));
        Execute.nShow = SW_SHOWNORMAL;
        Execute.lpIDList = ILCreateFromPathW(Folder);
        ok(ShellExecuteExW(&Execute), "The folder was not opened, error %lu\n", GetLastError());
        ILFree(Execute.lpIDList);
        PatchImport(Frame, "CreateEventW", RealCreateEventW, NULL);
        PatchImport(Frame, "PostMessageW", RealPostMessageW, NULL);
        if (Patched)
            PatchImport(Frame, "MsgWaitForMultipleObjects", RealMsgWaitForMultipleObjects, NULL);
        ok(Opening, "The shell was not asked for a folder window\n");
        ok(AnsweredWhileOpening, "The thread that waits for the folder window does not answer COM calls\n");
        Opening = FALSE;
    }
    else
    {
        skip("explorerframe.dll does not ask the shell for a folder window this way\n");
    }
    SetEvent(Go);
    CoWaitForMultipleHandles(0, INFINITE, 1, &Thread, &Index);
    ok(Answered && CallResult == CLASS_E_CLASSNOTAVAILABLE, "The call ended with 0x%08lx\n", CallResult);
    CloseHandle(Thread);
    if (WindowReady)
        CloseHandle(WindowReady);
    CloseHandle(Prepared);
    CloseHandle(Go);
    CloseHandle(Posted);
    UnregisterClassW(L"OpenFolderCaller", NULL);
    CoUninitialize();
}
