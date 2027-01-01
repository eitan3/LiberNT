/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A program of the Sound page expands into the pickers of its output and input device
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define COBJMACROS
#include <apitest.h>
#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <libernt/audiodevrouting.h>

#define ANSWER_LIMIT 10000
#define SETTLE_TIME 15000

typedef struct _SETTINGS
{
    PROCESS_INFORMATION Info;
    HWND Window;
} SETTINGS;

typedef struct _FOUND
{
    PCWSTR Class;
    PCWSTR Text;
    HWND Item[16];
    UINT Count;
} FOUND;

static LRESULT
Ask(HWND Window, UINT Message, WPARAM wParam, LPARAM lParam)
{
    DWORD_PTR Result = 0;
    BOOL Answered = SendMessageTimeoutW(Window, Message, wParam, lParam, SMTO_NORMAL, ANSWER_LIMIT, &Result) != 0;

    ok(Answered, "message %04x got no answer: %lu\n", Message, GetLastError());
    return Answered ? (LRESULT)Result : -1;
}

static void
Key(HWND Window, WPARAM VirtualKey)
{
    Ask(Window, WM_KEYDOWN, VirtualKey, 1);
    Ask(Window, WM_KEYUP, VirtualKey, 0xC0000001);
}

static BOOL
OpenSettings(PCWSTR Uri, SETTINGS *Settings)
{
    WCHAR Path[MAX_PATH], Command[MAX_PATH * 2];
    STARTUPINFOW Startup = { sizeof(Startup) };

    ZeroMemory(Settings, sizeof(*Settings));
    GetWindowsDirectoryW(Path, _countof(Path));
    lstrcatW(Path, L"\\ImmersiveControlPanel\\systemsettings.exe");
    wsprintfW(Command, L"\"%s\" %s", Path, Uri);
    if (!CreateProcessW(Path, Command, NULL, NULL, FALSE, 0, NULL, NULL, &Startup, &Settings->Info))
    {
        ok(0, "systemsettings.exe did not start: %lu\n", GetLastError());
        return FALSE;
    }
    WaitForInputIdle(Settings->Info.hProcess, INFINITE);
    Settings->Window = FindWindowW(L"LiberNTSettingsWindow", NULL);
    ok(Settings->Window != NULL, "The Settings window for %ls is missing\n", Uri);
    return Settings->Window != NULL;
}

static void
CloseSettings(SETTINGS *Settings)
{
    if (!Settings->Info.hProcess)
        return;
    if (Settings->Window)
        PostMessageW(Settings->Window, WM_CLOSE, 0, 0);
    WaitForSingleObject(Settings->Info.hProcess, 30000);
    CloseHandle(Settings->Info.hThread);
    CloseHandle(Settings->Info.hProcess);
}

static BOOL CALLBACK
FindControls(HWND Window, LPARAM Param)
{
    FOUND *Found = (FOUND *)Param;
    WCHAR Class[32], Text[128];

    if (GetClassNameW(Window, Class, _countof(Class)) && lstrcmpiW(Class, Found->Class))
        return TRUE;
    if (Found->Text)
    {
        GetWindowTextW(Window, Text, _countof(Text));
        if (lstrcmpW(Text, Found->Text))
            return TRUE;
    }
    if (Found->Count < _countof(Found->Item))
        Found->Item[Found->Count++] = Window;
    return TRUE;
}

static FOUND
Controls(HWND Window, PCWSTR Class, PCWSTR Text)
{
    FOUND Found = { Class, Text, { 0 }, 0 };

    EnumChildWindows(Window, FindControls, (LPARAM)&Found);
    return Found;
}

/* Whether two listings name the same windows in the same order */
static BOOL
SameControls(const FOUND *Left, const FOUND *Right)
{
    if (Left->Count != Right->Count)
        return FALSE;
    for (UINT i = 0; i < Left->Count; i++)
    {
        if (Left->Item[i] != Right->Item[i])
            return FALSE;
    }
    return TRUE;
}

/* Waits for the page to show the given number of child windows of a class and to keep them for a moment */
static BOOL
WaitCount(HWND Window, PCWSTR Class, UINT Wanted, FOUND *Found)
{
    FOUND Now, Last = { Class, NULL, { 0 }, 0 };
    DWORD Begin = GetTickCount();
    UINT Same = 0;

    do
    {
        Sleep(200);
        Now = Controls(Window, Class, NULL);
        Same = Now.Count == Wanted && SameControls(&Now, &Last) ? Same + 1 : 0;
        Last = Now;
    } while (Same < 4 && GetTickCount() - Begin < SETTLE_TIME);
    *Found = Now;
    return Now.Count == Wanted && Same >= 4;
}

/* The two drop-downs right below the button that hides the devices: the output and the input picker of the program */
static BOOL
AppPickers(HWND Window, HWND *Picker, HWND *Input)
{
    FOUND Hidden = Controls(Window, L"Button", L"Hide devices"), Combos;
    HWND Below[8] = { 0 };
    RECT Box, Combo;
    UINT Count = 0, i, first, second;
    LONG Top;

    if (Hidden.Count != 1)
        return FALSE;
    GetWindowRect(Hidden.Item[0], &Box);
    Combos = Controls(Window, L"ComboBox", NULL);
    for (i = 0; i < Combos.Count && Count < _countof(Below); i++)
    {
        GetWindowRect(Combos.Item[i], &Combo);
        if (Combo.top >= Box.bottom)
            Below[Count++] = Combos.Item[i];
    }
    if (Count < 2)
        return FALSE;
    for (first = 0, Top = 0x7fffffff, i = 0; i < Count; i++)
    {
        GetWindowRect(Below[i], &Combo);
        if (Combo.top < Top)
        {
            Top = Combo.top;
            first = i;
        }
    }
    for (second = first == 0 ? 1 : 0, Top = 0x7fffffff, i = 0; i < Count; i++)
    {
        if (i == first)
            continue;
        GetWindowRect(Below[i], &Combo);
        if (Combo.top < Top)
        {
            Top = Combo.top;
            second = i;
        }
    }
    *Picker = Below[first];
    *Input = Below[second];
    return TRUE;
}

/* The active endpoints of a flow, and the first of them that is not the default, with its place among them */
static BOOL
ActiveEndpoints(EDataFlow Flow, UINT *Count, UINT *Place, WCHAR *OtherId)
{
    IMMDeviceEnumerator *Enumerator = NULL;
    IMMDeviceCollection *Collection = NULL;
    IMMDevice *Device;
    WCHAR DefaultId[MAX_PATH] = L"";
    WCHAR *Id;
    UINT i;
    BOOL Found = FALSE;

    *Count = 0;
    *Place = 0;
    OtherId[0] = 0;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator, (void **)&Enumerator)))
        return FALSE;
    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(Enumerator, Flow, eConsole, &Device)))
    {
        if (SUCCEEDED(IMMDevice_GetId(Device, &Id)))
        {
            lstrcpynW(DefaultId, Id, MAX_PATH);
            CoTaskMemFree(Id);
        }
        IMMDevice_Release(Device);
    }
    if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(Enumerator, Flow, DEVICE_STATE_ACTIVE, &Collection)))
    {
        IMMDeviceCollection_GetCount(Collection, Count);
        for (i = 0; i < *Count; i++)
        {
            if (FAILED(IMMDeviceCollection_Item(Collection, i, &Device)))
                continue;
            if (SUCCEEDED(IMMDevice_GetId(Device, &Id)))
            {
                if (!OtherId[0] && lstrcmpW(Id, DefaultId))
                {
                    lstrcpynW(OtherId, Id, MAX_PATH);
                    *Place = i;
                }
                CoTaskMemFree(Id);
            }
            IMMDevice_Release(Device);
        }
        IMMDeviceCollection_Release(Collection);
        Found = TRUE;
    }
    IMMDeviceEnumerator_Release(Enumerator);
    return Found;
}

/* A silent stream of this process on the default render endpoint, so the page lists this program */
static IAudioClient *
HoldSession(void)
{
    IMMDeviceEnumerator *Enumerator = NULL;
    IMMDevice *Device = NULL;
    IAudioClient *Client = NULL;
    IAudioRenderClient *Render = NULL;
    WAVEFORMATEX *Format = NULL;
    BYTE *Data;
    UINT32 Frames;
    HRESULT hr;

    CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator, (void **)&Enumerator);
    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(Enumerator, eRender, eConsole, &Device)))
    {
        hr = IMMDevice_Activate(Device, &IID_IAudioClient, CLSCTX_INPROC_SERVER, NULL, (void **)&Client);
        IMMDevice_Release(Device);
        if (SUCCEEDED(hr))
            hr = IAudioClient_GetMixFormat(Client, &Format);
        if (SUCCEEDED(hr))
            hr = IAudioClient_Initialize(Client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_NOPERSIST, 1000000, 0, Format, NULL);
        if (SUCCEEDED(hr))
            hr = IAudioClient_GetService(Client, &IID_IAudioRenderClient, (void **)&Render);
        if (SUCCEEDED(hr))
            hr = IAudioClient_GetBufferSize(Client, &Frames);
        if (SUCCEEDED(hr))
            hr = IAudioRenderClient_GetBuffer(Render, Frames, &Data);
        if (SUCCEEDED(hr))
            hr = IAudioRenderClient_ReleaseBuffer(Render, Frames, AUDCLNT_BUFFERFLAGS_SILENT);
        if (SUCCEEDED(hr))
            hr = IAudioClient_Start(Client);
        CoTaskMemFree(Format);
        if (Render)
            IAudioRenderClient_Release(Render);
        if (FAILED(hr))
        {
            IAudioClient_Release(Client);
            Client = NULL;
        }
    }
    IMMDeviceEnumerator_Release(Enumerator);
    return Client;
}

START_TEST(AudioAppRows)
{
    SETTINGS Settings;
    FOUND Found, Hidden;
    HWND Show, Picker = NULL, Input = NULL;
    UINT Base = 0;
    IAudioClient *Client = NULL;
    WCHAR Program[MAX_PATH], OtherId[MAX_PATH], Text[MAX_PATH];
    UINT Renderers = 0, Capturers = 0, Place = 0, CapturePlace;
    LONG Error;
    LRESULT Count;

    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    GetModuleFileNameW(NULL, Program, MAX_PATH);
    MMDevAppRoutingName(Program, Program, MAX_PATH);
    if (!ActiveEndpoints(eRender, &Renderers, &Place, OtherId) || Renderers < 2)
        skip("Needs two active render endpoints\n");
    else
    {
        ActiveEndpoints(eCapture, &Capturers, &CapturePlace, Text);
        Client = HoldSession();
        ok(Client != NULL, "The stream of this program did not open\n");
        ok(MMDevAppRoutingWrite(eRender, Program, OtherId) == ERROR_SUCCESS, "The assignment was not written\n");
        if (Client && OpenSettings(L"ms-settings:sound", &Settings))
        {
            /* Collapsed: the program's row offers to show its devices, above the drop-downs of everyone */
            Hidden = Controls(Settings.Window, L"Button", L"Show devices");
            ok(Hidden.Count == 1, "%u rows offer to show their devices, expected the one of this program\n", Hidden.Count);
            Found = Controls(Settings.Window, L"ComboBox", NULL);
            Base = Found.Count;
            ok(Base >= 2, "%u drop-downs while collapsed, expected at least the two of the devices of everyone\n", Base);
            Show = Hidden.Count ? Hidden.Item[0] : NULL;
            if (Show && Base >= 2 && Base + 2 <= _countof(Found.Item))
            {
                /* Expanded: the pickers of the program follow its row, with its assigned device chosen */
                Ask(Show, BM_CLICK, 0, 0);
                ok(WaitCount(Settings.Window, L"ComboBox", Base + 2, &Found), "The pickers did not appear: %u drop-downs\n", Found.Count);
                Hidden = Controls(Settings.Window, L"Button", L"Hide devices");
                ok(Hidden.Count == 1, "%u rows offer to hide their devices\n", Hidden.Count);
                ok(AppPickers(Settings.Window, &Picker, &Input), "The two pickers below the program's row were not found\n");
                if (Found.Count == Base + 2 && Hidden.Count == 1 && Picker && Input)
                {
                    Count = Ask(Picker, CB_GETCOUNT, 0, 0);
                    ok(Count == (LRESULT)Renderers + 1, "The output picker lists %Id devices, expected %u and Default\n", (INT_PTR)Count, Renderers + 1);
                    Count = Ask(Picker, CB_GETCURSEL, 0, 0);
                    ok(Count == (LRESULT)Place + 1, "The output picker has %Id chosen, expected the assigned device at %u\n", (INT_PTR)Count, Place + 1);
                    Count = Ask(Input, CB_GETCOUNT, 0, 0);
                    ok(Count == (LRESULT)Capturers + 1, "The input picker lists %Id devices, expected %u and Default\n", (INT_PTR)Count, Capturers + 1);
                    ok(Ask(Input, CB_GETCURSEL, 0, 0) == 0, "The input picker does not start at Default\n");

                    /* Choosing Default returns the program to the default device, and the picker keeps showing it */
                    if (AppPickers(Settings.Window, &Picker, &Input))
                    {
                        Ask(Picker, CB_SHOWDROPDOWN, TRUE, 0);
                        Key(Picker, VK_HOME);
                        Key(Picker, VK_RETURN);
                    }
                    Error = MMDevAppRoutingRead(eRender, Program, Text, _countof(Text));
                    ok(Error == ERROR_FILE_NOT_FOUND, "The assignment is still stored after choosing Default: %ld\n", Error);
                    ok(WaitCount(Settings.Window, L"ComboBox", Base + 2, &Found), "The pickers went away after the choice: %u\n", Found.Count);
                    if (AppPickers(Settings.Window, &Picker, &Input))
                        ok(Ask(Picker, CB_GETCURSEL, 0, 0) == 0, "The output picker does not show Default after the choice\n");

                    /* Collapsing hides the pickers; expanding again shows both at Default */
                    Hidden = Controls(Settings.Window, L"Button", L"Hide devices");
                    ok(Hidden.Count == 1, "%u rows offer to hide their devices\n", Hidden.Count);
                    if (Hidden.Count)
                    {
                        Ask(Hidden.Item[0], BM_CLICK, 0, 0);
                        ok(WaitCount(Settings.Window, L"ComboBox", Base, &Found), "The pickers did not go away: %u\n", Found.Count);
                        Hidden = Controls(Settings.Window, L"Button", L"Show devices");
                        ok(Hidden.Count == 1, "%u rows offer to show their devices again\n", Hidden.Count);
                        if (Hidden.Count)
                        {
                            Ask(Hidden.Item[0], BM_CLICK, 0, 0);
                            ok(WaitCount(Settings.Window, L"ComboBox", Base + 2, &Found), "Expanding again did not bring the pickers back: %u\n", Found.Count);
                            if (AppPickers(Settings.Window, &Picker, &Input))
                                ok(Ask(Picker, CB_GETCURSEL, 0, 0) == 0 && Ask(Input, CB_GETCURSEL, 0, 0) == 0,
                                   "Expanding again did not show both pickers at Default\n");
                        }
                    }
                }
            }
            CloseSettings(&Settings);
        }
        ok(MMDevAppRoutingClear(eRender, Program) == ERROR_SUCCESS, "The assignment was not cleared\n");
        if (Client)
            IAudioClient_Release(Client);
    }
    CoUninitialize();
}
