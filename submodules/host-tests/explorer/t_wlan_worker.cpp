/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The network flyout asks the WLAN service on its worker only, in order, and loses no answer
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include <hostatl.h>
#include "base/shell/explorer/trayflyouts.cpp"
#include <hostcheck.h>
#include <hostkernel32.h>
#include <hostuser32.h>

#define SELF ((HWND)(ULONG_PTR)0x10)
#define WLAN ((HMODULE)(ULONG_PTR)0x20)
#define WM_DONE (WM_APP + 48)

/* A thread runs when the test lets it, so every interleaving below is a fixed one */
struct STARTED { LPTHREAD_START_ROUTINE Routine; LPVOID Parameter; };
static STARTED Started[16];
static unsigned First, Last, Starts;
static BOOL InWorker, NoThreads;

static char Calls[512];
static LONG Handles;
static DWORD ConnectError, ProfileError, DeleteError;
static BOOL Radio;
static void (*DuringConnect)(void), (*DuringQuery)(void);
static WLAN_NOTIFICATION_CALLBACK Callback;
static PVOID CallbackContext;

struct POSTED { HWND Window; UINT Message; WPARAM Param1; LPARAM Param2; };
static POSTED Posted[64];
static unsigned Posts, Timers[32];

static void
Call(const char *Name)
{
    HOST_CHECK_MSG(InWorker, "%s runs on the thread of the taskbar", Name);
    HOST_CHECK(strlen(Calls) + strlen(Name) + 2 < sizeof(Calls));
    strcat(Calls, Name);
    strcat(Calls, " ");
}

static DWORD WINAPI FakeOpen(DWORD Version, PVOID Reserved, PDWORD Negotiated, PHANDLE Handle)
{
    Call("open");
    *Negotiated = Version;
    *Handle = (HANDLE)(ULONG_PTR)0x30;
    Handles++;
    return ERROR_SUCCESS;
}
static DWORD WINAPI FakeClose(HANDLE Handle, PVOID Reserved) { Call("close"); Handles--; HOST_CHECK(Handles >= 0); return ERROR_SUCCESS; }
static VOID WINAPI FakeFree(PVOID Memory) { free(Memory); }
static DWORD WINAPI FakeEnum(HANDLE Handle, PVOID Reserved, PWLAN_INTERFACE_INFO_LIST *List)
{
    Call("enum");
    *List = (PWLAN_INTERFACE_INFO_LIST)calloc(1, sizeof(**List));
    (*List)->dwNumberOfItems = 1;
    return ERROR_SUCCESS;
}
static DWORD WINAPI FakeList(HANDLE Handle, const GUID *Interface, DWORD Flags, PVOID Reserved, PWLAN_AVAILABLE_NETWORK_LIST *List) { Call("list"); return ERROR_NOT_FOUND; }
static DWORD WINAPI FakeScan(HANDLE Handle, const GUID *Interface, const PDOT11_SSID Ssid, const PWLAN_RAW_DATA Data, PVOID Reserved) { Call("scan"); return ERROR_SUCCESS; }
static DWORD WINAPI FakeConnect(HANDLE Handle, const GUID *Interface, const PWLAN_CONNECTION_PARAMETERS Parameters, PVOID Reserved)
{
    Call("connect");
    HOST_CHECK(Parameters->strProfile && !lstrcmpW(Parameters->strProfile, L"Net"));
    if (DuringConnect)
        DuringConnect();
    return ConnectError;
}
static DWORD WINAPI FakeDisconnect(HANDLE Handle, const GUID *Interface, PVOID Reserved) { Call("disconnect"); return ERROR_SUCCESS; }
static DWORD WINAPI FakeSetProfile(HANDLE Handle, const GUID *Interface, DWORD Flags, LPCWSTR Xml, LPCWSTR Security, BOOL Overwrite, PVOID Reserved, DWORD *Reason) { Call("profile"); return ProfileError; }
static DWORD WINAPI FakeDeleteProfile(HANDLE Handle, const GUID *Interface, LPCWSTR Name, PVOID Reserved) { Call("delete"); HOST_CHECK(!lstrcmpW(Name, L"Net")); return DeleteError; }
static DWORD WINAPI FakeRegister(HANDLE Handle, DWORD Source, BOOL Ignore, WLAN_NOTIFICATION_CALLBACK Function, PVOID Context, PVOID Reserved, PDWORD Previous)
{
    Call("watch");
    Callback = Function;
    CallbackContext = Context;
    return ERROR_SUCCESS;
}
static DWORD WINAPI FakeQuery(HANDLE Handle, const GUID *Interface, WLAN_INTF_OPCODE Code, PVOID Reserved, PDWORD Size, PVOID *Data, WLAN_OPCODE_VALUE_TYPE *Type)
{
    PWLAN_RADIO_STATE State = (PWLAN_RADIO_STATE)calloc(1, sizeof(*State));

    Call("query");
    State->dwNumberOfPhys = 1;
    State->PhyRadioState[0].dot11SoftwareRadioState = Radio ? dot11_radio_state_on : dot11_radio_state_off;
    State->PhyRadioState[0].dot11HardwareRadioState = dot11_radio_state_on;
    *Data = State;
    if (DuringQuery)
        DuringQuery();
    return ERROR_SUCCESS;
}
static DWORD WINAPI FakeSet(HANDLE Handle, const GUID *Interface, WLAN_INTF_OPCODE Code, DWORD Size, const VOID *Data, PVOID Reserved)
{
    Radio = ((const WLAN_PHY_RADIO_STATE *)Data)->dot11SoftwareRadioState == dot11_radio_state_on;
    Call(Radio ? "on" : "off");
    return ERROR_SUCCESS;
}

extern "C" HMODULE WINAPI LoadLibraryW(LPCWSTR Name) { return WLAN; }
extern "C" BOOL WINAPI FreeLibrary(HMODULE Module) { return TRUE; }
extern "C" FARPROC WINAPI GetProcAddress(HMODULE Module, LPCSTR Name)
{
    static const struct { const char *Name; void *Function; } Functions[] =
    {
        { "WlanOpenHandle", (void *)FakeOpen }, { "WlanCloseHandle", (void *)FakeClose }, { "WlanFreeMemory", (void *)FakeFree },
        { "WlanEnumInterfaces", (void *)FakeEnum }, { "WlanGetAvailableNetworkList", (void *)FakeList }, { "WlanScan", (void *)FakeScan },
        { "WlanConnect", (void *)FakeConnect }, { "WlanDisconnect", (void *)FakeDisconnect }, { "WlanSetProfile", (void *)FakeSetProfile },
        { "WlanDeleteProfile", (void *)FakeDeleteProfile }, { "WlanRegisterNotification", (void *)FakeRegister },
        { "WlanQueryInterface", (void *)FakeQuery }, { "WlanSetInterface", (void *)FakeSet },
    };

    for (const auto &Entry : Functions)
    {
        if (!strcmp(Entry.Name, Name))
            return (FARPROC)Entry.Function;
    }
    HOST_CHECK_MSG(FALSE, "%s", Name);
    return NULL;
}

extern "C" HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES Security, SIZE_T Stack, LPTHREAD_START_ROUTINE Routine, LPVOID Parameter, DWORD Flags, LPDWORD Id)
{
    if (NoThreads)
        return NULL;
    HOST_CHECK(Last - First < 16);
    Started[Last++ % 16] = { Routine, Parameter };
    Starts++;
    return (HANDLE)(ULONG_PTR)0x40;
}
extern "C" BOOL WINAPI CloseHandle(HANDLE Handle) { return TRUE; }

/* No lock is ever held by the other side here: only one of the two runs at a time */
extern "C" VOID WINAPI AcquireSRWLockExclusive(PSRWLOCK Lock) { HOST_CHECK(!Lock->Ptr); Lock->Ptr = (PVOID)1; }
extern "C" VOID WINAPI ReleaseSRWLockExclusive(PSRWLOCK Lock) { HOST_CHECK(Lock->Ptr != 0); Lock->Ptr = 0; }
extern "C" VOID WINAPI AcquireSRWLockShared(PSRWLOCK Lock) { AcquireSRWLockExclusive(Lock); }
extern "C" VOID WINAPI ReleaseSRWLockShared(PSRWLOCK Lock) { ReleaseSRWLockExclusive(Lock); }

extern "C" ULONG WINAPI GetAdaptersAddresses(ULONG Family, ULONG Flags, PVOID Reserved, PIP_ADAPTER_ADDRESSES Addresses, PULONG Size) { return ERROR_NO_DATA; }
extern "C" LSTATUS WINAPI RegOpenKeyExW(HKEY Key, LPCWSTR Name, DWORD Options, REGSAM Access, PHKEY Result) { return ERROR_FILE_NOT_FOUND; }
extern "C" LSTATUS WINAPI RegCreateKeyExW(HKEY Key, LPCWSTR Name, DWORD Reserved, LPWSTR Class, DWORD Options, REGSAM Access, const LPSECURITY_ATTRIBUTES Security, PHKEY Result, LPDWORD Disposition) { return ERROR_ACCESS_DENIED; }

extern "C" BOOL WINAPI PostMessageW(HWND Window, UINT Message, WPARAM Param1, LPARAM Param2)
{
    HOST_CHECK(Posts < 64);
    Posted[Posts++] = { Window, Message, Param1, Param2 };
    return TRUE;
}
extern "C" UINT_PTR WINAPI SetTimer(HWND Window, UINT_PTR Id, UINT Elapse, TIMERPROC Function) { Timers[Id] = 1; return Id; }
extern "C" BOOL WINAPI KillTimer(HWND Window, UINT_PTR Id) { Timers[Id] = 0; return TRUE; }
extern "C" BOOL WINAPI InvalidateRect(HWND Window, const RECT *Rect, BOOL Erase) { return TRUE; }
extern "C" BOOL WINAPI SetWindowPos(HWND Window, HWND After, int X, int Y, int Width, int Height, UINT Flags) { return TRUE; }
extern "C" HWND WINAPI GetWindow(HWND Window, UINT Command) { return NULL; }
extern "C" BOOL WINAPI GetWindowRect(HWND Window, LPRECT Rect) { return SetRect(Rect, 0, 760, 1280, 800); }
extern "C" HMONITOR WINAPI MonitorFromRect(const RECT *Rect, DWORD Flags) { return (HMONITOR)1; }
extern "C" HMONITOR WINAPI MonitorFromWindow(HWND Window, DWORD Flags) { return (HMONITOR)1; }
extern "C" HMONITOR WINAPI MonitorFromPoint(POINT Point, DWORD Flags) { return (HMONITOR)1; }
extern "C" BOOL WINAPI GetMonitorInfoW(HMONITOR Monitor, LPMONITORINFO Info)
{
    SetRect(&Info->rcMonitor, 0, 0, 1280, 800);
    SetRect(&Info->rcWork, 0, 0, 1280, 760);
    return TRUE;
}
extern "C" HDC WINAPI GetDC(HWND Window) { return (HDC)1; }
extern "C" int WINAPI ReleaseDC(HWND Window, HDC Dc) { return 1; }
extern "C" int WINAPI GetDeviceCaps(HDC Dc, int Index) { return 96; }
extern "C" int WINAPI MulDiv(int Number, int Numerator, int Denominator) { return (int)((LONGLONG)Number * Numerator / Denominator); }

/* The constructors of the ATL module */
extern "C" BOOL WINAPI GetModuleHandleExW(DWORD Options, LPCWSTR Name, HMODULE *Module) { *Module = (HMODULE)1; return TRUE; }
extern "C" VOID WINAPI InitializeCriticalSection(LPCRITICAL_SECTION Section) { }
extern "C" VOID WINAPI DeleteCriticalSection(LPCRITICAL_SECTION Section) { }
extern "C" LPVOID WINAPI VirtualAlloc(LPVOID Address, SIZE_T Size, DWORD Type, DWORD Protect) { return calloc(1, Size); }
extern "C" BOOL WINAPI VirtualFree(LPVOID Address, SIZE_T Size, DWORD Type) { free(Address); return TRUE; }
extern "C" HANDLE WINAPI GetCurrentProcess(VOID) { return (HANDLE)-1; }
extern "C" BOOL WINAPI FlushInstructionCache(HANDLE Process, LPCVOID Address, SIZE_T Size) { return TRUE; }
extern "C" HWND WINAPI GetAncestor(HWND Window, UINT Flags) { return NULL; }
extern "C" HWND WINAPI CreateWindowExW(DWORD ExStyle, LPCWSTR Class, LPCWSTR Name, DWORD Style, int X, int Y, int Width, int Height, HWND Parent, HMENU Menu, HINSTANCE Instance, LPVOID Parameter) { return NULL; }
extern "C" ULONGLONG WINAPI GetTickCount64(VOID) { return 1000; }
VOID ShellClosePlasmaStyle(HLNTSTYLE *Style) { }
HANDLE hProcessHeap = (HANDLE)1;

static void
RunOne(void)
{
    STARTED Thread = Started[First % 16];
    BOOL Before = InWorker;

    HOST_CHECK_MSG(First != Last, "no worker was started");
    if (First == Last)
        return;
    First++;
    InWorker = TRUE;
    Thread.Routine(Thread.Parameter);
    InWorker = Before;
}

static void
RunThreads(void)
{
    while (First != Last)
        RunOne();
}

/* What the window got; nothing else is delivered */
static unsigned
Deliver(CTrayNetworkWnd &Wnd, UINT Message)
{
    unsigned Count = 0, Total = Posts;
    LRESULT Result;

    for (unsigned i = 0; i < Total; i++)
    {
        if (Posted[i].Message != Message || Posted[i].Window != SELF)
            continue;
        Count++;
        HOST_CHECK(Wnd.ProcessWindowMessage(SELF, Message, Posted[i].Param1, Posted[i].Param2, Result, 0));
    }
    return Count;
}

static void
Reset(void)
{
    Calls[0] = 0;
    Posts = Starts = 0;
    ConnectError = ProfileError = DeleteError = ERROR_SUCCESS;
    DuringConnect = DuringQuery = NULL;
}

static void
AddRow(CTrayNetworkWnd &Wnd, BOOL Connected, BOOL Profile)
{
    TFYNETROW Row = {};

    lstrcpyW(Row.szName, L"Net");
    if (Profile)
        lstrcpyW(Row.szProfile, L"Net");
    Row.nType = 2;
    Row.bConnected = Connected;
    Row.bHasProfile = Profile;
    Row.bSecure = TRUE;
    Row.auth = DOT11_AUTH_ALGO_RSNA_PSK;
    Wnd.m_Rows.SetCount(0);
    Wnd.m_Rows.Add(Row);
    Wnd.m_iSel = 0;
    lstrcpyW(Wnd.m_szSelName, L"Net");
}

#define SAME(Text) HOST_CHECK_MSG(!strcmp(Calls, Text), "the service saw '%s'", Calls)

static void
CheckButtons(void)
{
    CTrayNetworkWnd Wnd;

    Wnd.m_hWnd = SELF;
    Reset();
    AddRow(Wnd, FALSE, FALSE);
    Wnd.ConnectRow(0, L"password");
    HOST_CHECK(Wnd.m_bConnecting && !lstrcmpW(Wnd.m_Rows[0].szStatus, L"Connecting..."));
    SAME("");
    RunOne();
    SAME("open watch open profile connect close ");
    HOST_CHECK(Deliver(Wnd, WM_DONE) == 1 && Timers[TFY_TIMER_POLL]);
    RunThreads();

    Reset();
    Wnd.CancelConnect(0);
    HOST_CHECK(!Wnd.m_bConnecting && !Timers[TFY_TIMER_POLL]);
    SAME("");
    RunOne();
    SAME("open disconnect close ");
    Deliver(Wnd, WM_DONE);
    RunThreads();

    Reset();
    AddRow(Wnd, TRUE, TRUE);
    Wnd.DisconnectRow(0);
    HOST_CHECK(!Wnd.m_Rows[0].bConnected);
    RunOne();
    SAME("open disconnect close ");
    Deliver(Wnd, WM_DONE);
    RunThreads();

    Reset();
    AddRow(Wnd, TRUE, TRUE);
    Wnd.ForgetRow(0);
    Wnd.ForgetRow(0);
    RunOne();
    SAME("open disconnect delete close ");
    Deliver(Wnd, WM_DONE);
    RunThreads();

    Reset();
    Wnd.UnloadWlan();
    SAME("");
    RunThreads();
    SAME("close ");
    HOST_CHECK_MSG(Handles == 0, "%ld handles stay open", (long)Handles);
    Wnd.m_hWnd = NULL;
}

static void
CheckFailures(void)
{
    CTrayNetworkWnd Wnd;

    Wnd.m_hWnd = SELF;
    for (int i = 0; i < 3; i++)
    {
        Reset();
        AddRow(Wnd, FALSE, i == 2);
        if (i == 0)
            ProfileError = ERROR_BAD_PROFILE;
        else if (i == 1)
            ConnectError = ERROR_NOT_FOUND;
        else
            DeleteError = ERROR_NOT_FOUND;
        if (i == 2)
            Wnd.ForgetRow(0);
        else
            Wnd.ConnectRow(0, L"password");
        RunOne();
        HOST_CHECK(Deliver(Wnd, WM_DONE) == 1);
        HOST_CHECK(!Wnd.m_bConnecting && !Timers[TFY_TIMER_POLL]);
        HOST_CHECK(!lstrcmpW(Wnd.m_Rows[0].szStatus, i == 0 ? L"Can't save the network profile" :
                             i == 1 ? L"Can't connect to this network" : L"Can't forget this network"));
        RunThreads();
    }

    Reset();
    AddRow(Wnd, FALSE, FALSE);
    NoThreads = TRUE;
    Wnd.ConnectRow(0, L"password");
    NoThreads = FALSE;
    HOST_CHECK(!Wnd.m_bConnecting && !lstrcmpW(Wnd.m_Rows[0].szStatus, L"Can't connect to this network"));
    Wnd.UnloadWlan();
    RunThreads();
    Wnd.m_hWnd = NULL;
}

/* While the service still connects the user cancels, connects again and closes the window */
static CTrayNetworkWnd *Slow;

static void
Impatient(void)
{
    BOOL Before = InWorker;

    DuringConnect = NULL;
    InWorker = FALSE;
    Slow->CancelConnect(0);
    Slow->ConnectRow(0, L"password");
    Slow->UnloadWlan();
    InWorker = Before;
}

static void
CheckSlowService(void)
{
    CTrayNetworkWnd Wnd;

    Wnd.m_hWnd = SELF;
    Slow = &Wnd;
    Reset();
    AddRow(Wnd, FALSE, FALSE);
    DuringConnect = Impatient;
    ConnectError = ERROR_NOT_FOUND;
    Wnd.ConnectRow(0, L"password");
    HOST_CHECK(Starts == 1);
    RunOne();
    SAME("open watch open profile connect close open disconnect close open profile connect close close ");
    HOST_CHECK(Handles == 0);

    for (unsigned i = 0, Seen = 0; i < Posts; i++)
    {
        LRESULT Result;

        if (Posted[i].Message != WM_DONE)
            continue;
        Seen++;
        Wnd.ProcessWindowMessage(SELF, WM_DONE, Posted[i].Param1, Posted[i].Param2, Result, 0);
        HOST_CHECK_MSG(Wnd.m_bConnecting == (Seen < 3), "only the answer to the last request counts");
    }
    HOST_CHECK(!Wnd.m_bConnecting);
    RunThreads();
    Wnd.m_hWnd = NULL;
}

static void
SwitchOff(void)
{
    BOOL Before = InWorker;

    DuringQuery = NULL;
    InWorker = FALSE;
    TrayNetwork_SetWifi(FALSE);
    InWorker = Before;
}

/* The switch moves after the worker read the old state; nobody may see it jump back */
static void
CheckSwitch(void)
{
    TRAY_NET_ROW Rows[4];
    BOOL On;
    INT Interfaces;

    Reset();
    Radio = TRUE;
    TrayNetwork_Refresh(SELF, FALSE);
    RunThreads();
    TrayNetwork_GetRows(Rows, 4, &On, &Interfaces);
    HOST_CHECK(On && Interfaces == 1);

    Reset();
    DuringQuery = SwitchOff;
    TrayNetwork_Refresh(SELF, FALSE);
    RunOne();
    TrayNetwork_GetRows(Rows, 4, &On, &Interfaces);
    HOST_CHECK_MSG(!On, "the switch jumps back before the service has the request");
    HOST_CHECK(g_NetRadioState == FALSE);
    RunThreads();
    HOST_CHECK(!Radio);
    TrayNetwork_GetRows(Rows, 4, &On, &Interfaces);
    HOST_CHECK(!On && Posts && Posted[Posts - 1].Message == TRAY_WM_NETREFRESH);

    TrayNetwork_SetWifi(TRUE);
    TrayNetwork_GetRows(Rows, 4, &On, &Interfaces);
    HOST_CHECK(On && !Radio);
    RunThreads();
    HOST_CHECK(Radio);
    HOST_CHECK(Handles == 0);
}

int
main(void)
{
    CheckButtons();
    CheckFailures();
    CheckSlowService();
    CheckSwitch();
    return HOST_CHECK_DONE();
}
