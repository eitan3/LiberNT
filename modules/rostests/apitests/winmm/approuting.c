/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A wave mapper stream of a program opens on the endpoint assigned to that program
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define COBJMACROS
#include <apitest.h>
#include <windows.h>
#include <shellapi.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <mmsystem.h>
#include <libernt/audiodevrouting.h>

#define CHILD_WAIT 60000
#define RATE 44100

/* The endpoint of the session of this process on a flow, when it has one on an active endpoint */
static BOOL own_session_endpoint(EDataFlow flow, WCHAR *found)
{
    IMMDeviceEnumerator *enumerator = NULL;
    IMMDeviceCollection *collection = NULL;
    IMMDevice *device;
    IAudioSessionManager2 *manager;
    IAudioSessionEnumerator *sessions;
    LPWSTR id;
    UINT count = 0, i;
    int total, s;

    found[0] = 0;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator, (void **)&enumerator)))
        return FALSE;
    if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(enumerator, flow, DEVICE_STATE_ACTIVE, &collection)))
    {
        IMMDeviceCollection_GetCount(collection, &count);
        for (i = 0; i < count && !found[0]; i++)
        {
            if (FAILED(IMMDeviceCollection_Item(collection, i, &device)))
                continue;
            id = NULL;
            IMMDevice_GetId(device, &id);
            if (id && SUCCEEDED(IMMDevice_Activate(device, &IID_IAudioSessionManager2, CLSCTX_INPROC_SERVER, NULL,
                                                   (void **)&manager)))
            {
                if (SUCCEEDED(IAudioSessionManager2_GetSessionEnumerator(manager, &sessions)))
                {
                    IAudioSessionEnumerator_GetCount(sessions, &total);
                    for (s = 0; s < total && !found[0]; s++)
                    {
                        IAudioSessionControl *control;
                        IAudioSessionControl2 *control2;
                        DWORD pid = 0;

                        if (FAILED(IAudioSessionEnumerator_GetSession(sessions, s, &control)))
                            continue;
                        if (SUCCEEDED(IAudioSessionControl_QueryInterface(control, &IID_IAudioSessionControl2, (void **)&control2)))
                        {
                            IAudioSessionControl2_GetProcessId(control2, &pid);
                            if (pid == GetCurrentProcessId())
                                lstrcpynW(found, id, MAX_PATH);
                            IAudioSessionControl2_Release(control2);
                        }
                        IAudioSessionControl_Release(control);
                    }
                    IAudioSessionEnumerator_Release(sessions);
                }
                IAudioSessionManager2_Release(manager);
            }
            CoTaskMemFree(id);
            IMMDevice_Release(device);
        }
        IMMDeviceCollection_Release(collection);
    }
    IMMDeviceEnumerator_Release(enumerator);
    return found[0] != 0;
}

/* 0 when the wave mapper stream of this process is on the wanted endpoint, 1 when it is on another one */
static int child(EDataFlow flow, LPCWSTR wanted)
{
    WAVEFORMATEX format = { WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0 };
    WCHAR found[MAX_PATH];
    BOOL opened, found_any;
    int result;

    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
        return 1001;
    if (flow == eRender)
    {
        HWAVEOUT wave;

        opened = waveOutOpen(&wave, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR;
        found_any = opened && own_session_endpoint(eRender, found);
        if (opened)
            waveOutClose(wave);
    }
    else
    {
        HWAVEIN wave;

        opened = waveInOpen(&wave, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR;
        found_any = opened && own_session_endpoint(eCapture, found);
        if (opened)
            waveInClose(wave);
    }
    result = !opened ? 1002 : !found_any ? 1003 : !lstrcmpW(found, wanted) ? 0 : 1;
    CoUninitialize();
    return result;
}

/* The exit code of a child of this test, or 0xffffffff when it did not run */
static DWORD run_child(LPCWSTR flow, LPCWSTR wanted)
{
    WCHAR own[MAX_PATH], command[MAX_PATH * 3];
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION process = { 0 };
    DWORD exit = 0xffffffff;

    if (!GetModuleFileNameW(NULL, own, MAX_PATH))
        return exit;
    swprintf(command, ARRAYSIZE(command), L"\"%s\" approuting child %s %s", own, flow, wanted);
    if (!CreateProcessW(own, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
    {
        ok(0, "CreateProcessW failed: %lu\n", GetLastError());
        return exit;
    }
    CloseHandle(process.hThread);
    if (WaitForSingleObject(process.hProcess, CHILD_WAIT) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &exit);
    else
        ok(0, "The child did not exit\n");
    CloseHandle(process.hProcess);
    return exit;
}

static BOOL expect_child(LPCWSTR flow, LPCWSTR wanted, DWORD expected, const char *what)
{
    DWORD exit = run_child(flow, wanted);

    ok(exit == expected, "%s: the child exited %lu, expected %lu\n", what, exit, expected);
    return exit == expected;
}

/* The current default endpoint of a flow and another active one */
static BOOL two_endpoints(IMMDeviceEnumerator *enumerator, EDataFlow flow, WCHAR *current, WCHAR *other)
{
    IMMDeviceCollection *collection;
    IMMDevice *device;
    UINT count = 0, i;
    WCHAR *id;
    HRESULT hr;

    hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, flow, eConsole, &device);
    if (FAILED(hr))
        return FALSE;
    hr = IMMDevice_GetId(device, &id);
    IMMDevice_Release(device);
    if (FAILED(hr))
        return FALSE;
    lstrcpynW(current, id, MAX_PATH);
    CoTaskMemFree(id);
    other[0] = 0;
    hr = IMMDeviceEnumerator_EnumAudioEndpoints(enumerator, flow, DEVICE_STATE_ACTIVE, &collection);
    if (FAILED(hr))
        return FALSE;
    IMMDeviceCollection_GetCount(collection, &count);
    for (i = 0; i < count && !other[0]; i++)
    {
        if (FAILED(IMMDeviceCollection_Item(collection, i, &device)))
            continue;
        if (SUCCEEDED(IMMDevice_GetId(device, &id)))
        {
            if (lstrcmpW(id, current))
                lstrcpynW(other, id, MAX_PATH);
            CoTaskMemFree(id);
        }
        IMMDevice_Release(device);
    }
    IMMDeviceCollection_Release(collection);
    return other[0] != 0;
}

static void run_tests(void)
{
    WCHAR own[MAX_PATH], program[MAX_PATH], current[MAX_PATH], other[MAX_PATH];
    IMMDeviceEnumerator *enumerator;
    EDataFlow flow;

    if (!GetModuleFileNameW(NULL, own, MAX_PATH))
        return;
    MMDevAppRoutingName(own, program, ARRAYSIZE(program));
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator,
                                (void **)&enumerator)))
        return;
    for (flow = eRender; ; flow = eCapture)
    {
        LPCWSTR name = flow == eRender ? L"render" : L"capture";

        if (!two_endpoints(enumerator, flow, current, other))
            skip("Needs two active %ls endpoints\n", name);
        else
        {
            expect_child(name, current, 0, "unassigned");
            ok(MMDevAppRoutingWrite(flow, program, other) == ERROR_SUCCESS, "The %ls assignment was not written\n", name);
            expect_child(name, other, 0, "assigned");
            expect_child(name, current, 1, "assigned");
            ok(MMDevAppRoutingClear(flow, program) == ERROR_SUCCESS, "The %ls assignment was not cleared\n", name);
            expect_child(name, current, 0, "cleared");
        }
        if (flow == eCapture)
            break;
    }
    IMMDeviceEnumerator_Release(enumerator);
}

START_TEST(approuting)
{
    WCHAR flow[16], wanted[MAX_PATH];
    LPWSTR *argv;
    int argc;

    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc >= 5 && !lstrcmpiW(argv[2], L"child"))
    {
        lstrcpynW(flow, argv[3], ARRAYSIZE(flow));
        lstrcpynW(wanted, argv[4], ARRAYSIZE(wanted));
        ExitProcess((UINT)(!lstrcmpiW(flow, L"render") ? child(eRender, wanted) : child(eCapture, wanted)));
    }
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
        return;
    run_tests();
    CoUninitialize();
}
