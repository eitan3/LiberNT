/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A program opens the endpoint assigned to it, and only that program
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define COBJMACROS
#include <apitest.h>
#include <mmdeviceapi.h>
#include <libernt/audiodevrouting.h>

#include "sessionharness.h"

#define CHILD_WAIT 60000
#define CHILD_READY_WAIT 20000
#define ENDPOINTS_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render"

static WCHAR child_path[MAX_PATH];

static BOOL find_child(void)
{
    DWORD length = GetModuleFileNameW(NULL, child_path, MAX_PATH);
    WCHAR *separator = length && length < MAX_PATH ? wcsrchr(child_path, L'\\') : NULL;

    if (!separator)
        return FALSE;
    lstrcpyW(separator + 1, L"mmdevapi_child.exe");
    return TRUE;
}

/* The endpoint the child asks for by default; 0xffffffff when it did not run */
static DWORD run_child(LPCWSTR mode, LPCWSTR argument)
{
    WCHAR command[MAX_PATH * 3];
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION process = { 0 };
    DWORD exit = 0xffffffff;

    swprintf(command, ARRAYSIZE(command), L"\"%s\" %s %s", child_path, mode, argument);
    if (!CreateProcessW(child_path, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
    {
        ok(0, "CreateProcessW(%ls %ls) failed: %lu\n", mode, argument, GetLastError());
        return exit;
    }
    CloseHandle(process.hThread);
    if (WaitForSingleObject(process.hProcess, CHILD_WAIT) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &exit);
    else
        ok(0, "The child %ls %ls did not exit\n", mode, argument);
    CloseHandle(process.hProcess);
    return exit;
}

static BOOL expect_child(LPCWSTR mode, LPCWSTR argument, DWORD expected, const char *what)
{
    DWORD exit = run_child(mode, argument);

    ok(exit == expected, "%s: the child exited %lu, expected %lu\n", what, exit, expected);
    return exit == expected;
}

/* The current default render endpoint and another active one */
static BOOL two_endpoints(IMMDeviceEnumerator *enumerator, WCHAR *current, WCHAR *other)
{
    IMMDeviceCollection *collection;
    IMMDevice *device;
    UINT count = 0, i;
    WCHAR *id;
    HRESULT hr;

    hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device);
    if (FAILED(hr))
        return FALSE;
    hr = IMMDevice_GetId(device, &id);
    IMMDevice_Release(device);
    if (FAILED(hr))
        return FALSE;
    lstrcpynW(current, id, MAX_PATH);
    CoTaskMemFree(id);
    other[0] = 0;
    hr = IMMDeviceEnumerator_EnumAudioEndpoints(enumerator, eRender, DEVICE_STATE_ACTIVE, &collection);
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

/* The state the audio service stores for an endpoint; FALSE without the right to write it */
static BOOL set_endpoint_state(LPCWSTR id, DWORD state)
{
    WCHAR path[MAX_PATH];
    LPCWSTR guid = wcsrchr(id, L'{');
    HKEY key;
    LONG error;

    if (!guid)
        return FALSE;
    swprintf(path, ARRAYSIZE(path), L"%s\\%s", ENDPOINTS_KEY, guid);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
        return FALSE;
    error = RegSetValueExW(key, L"DeviceState", 0, REG_DWORD, (const BYTE *)&state, sizeof(state));
    RegCloseKey(key);
    return error == ERROR_SUCCESS;
}

/* A child that listens for a change of its default, told to move to another endpoint while it runs */
static DWORD run_watch_child(LPCWSTR wanted)
{
    WCHAR ready_name[MAX_PATH], stop_name[MAX_PATH], command[MAX_PATH * 3];
    STARTUPINFOW startup = { sizeof(startup) };
    PROCESS_INFORMATION process = { 0 };
    HANDLE ready = NULL, stop = NULL, handles[2];
    DWORD exit = 0xffffffff, wait = WAIT_FAILED;
    LONG error;

    TestEventNames(GetCurrentProcessId(), ready_name, stop_name, MAX_PATH);
    ready = CreateEventW(NULL, TRUE, FALSE, ready_name);
    stop = CreateEventW(NULL, TRUE, FALSE, stop_name);
    if (!ready || !stop)
    {
        ok(0, "The sync events were not made: %lu\n", GetLastError());
        goto done;
    }
    swprintf(command, ARRAYSIZE(command), L"\"%s\" default-watch %lu", child_path, GetCurrentProcessId());
    if (!CreateProcessW(child_path, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
    {
        ok(0, "CreateProcessW(default-watch) failed: %lu\n", GetLastError());
        goto done;
    }
    CloseHandle(process.hThread);
    handles[0] = ready;
    handles[1] = process.hProcess;
    wait = WaitForMultipleObjects(2, handles, FALSE, CHILD_READY_WAIT);
    ok(wait == WAIT_OBJECT_0, "The listening child never signalled readiness: %lu\n", wait);
    if (wait != WAIT_OBJECT_0)
        TerminateProcess(process.hProcess, 2);
    else
    {
        error = MMDevAppRoutingWrite(eRender, child_path, wanted);
        ok(error == ERROR_SUCCESS, "The assignment of the listening child was not written: %ld\n", error);
        wait = WaitForSingleObject(process.hProcess, CHILD_WAIT);
        ok(wait == WAIT_OBJECT_0, "The listening child did not exit: %lu\n", wait);
    }
    if (wait == WAIT_OBJECT_0 || wait == WAIT_OBJECT_0 + 1)
        GetExitCodeProcess(process.hProcess, &exit);
    CloseHandle(process.hProcess);
done:
    if (stop)
        CloseHandle(stop);
    if (ready)
        CloseHandle(ready);
    return exit;
}

START_TEST(approuting)
{
    IMMDeviceEnumerator *enumerator;
    IMMDevice *device;
    WCHAR current[MAX_PATH], other[MAX_PATH];
    LPWSTR id;
    HRESULT hr;

    hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ok(hr == S_OK, "CoInitializeEx %#lx\n", hr);
    hr = CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator, (void **)&enumerator);
    ok(hr == S_OK, "CoCreateInstance %#lx\n", hr);
    if (FAILED(hr))
    {
        CoUninitialize();
        return;
    }
    if (!find_child())
        skip("mmdevapi_child.exe is not next to this test\n");
    else if (!two_endpoints(enumerator, current, other))
        skip("Needs two active render endpoints\n");
    else
    {
        /* Nothing assigned: the child follows the default like this process */
        expect_child(L"default-id", current, 0, "unassigned");
        expect_child(L"default-id", other, 1, "unassigned");

        /* The assigned program lands on the assigned device; this process keeps the default */
        ok(MMDevAppRoutingWrite(eRender, child_path, other) == ERROR_SUCCESS, "The assignment was not written\n");
        expect_child(L"default-id", other, 0, "assigned");
        expect_child(L"default-id", current, 1, "assigned");
        hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device);
        ok(hr == S_OK, "GetDefaultAudioEndpoint of this process %#lx\n", hr);
        if (SUCCEEDED(hr))
        {
            id = NULL;
            hr = IMMDevice_GetId(device, &id);
            ok(hr == S_OK && id && !lstrcmpW(id, current), "This process keeps the default %ls, got %ls\n", current,
               id ? id : L"(none)");
            CoTaskMemFree(id);
            IMMDevice_Release(device);
        }

        /* A device asked for by its id is never redirected */
        expect_child(L"explicit-id", current, 0, "explicit id");
        expect_child(L"explicit-id", other, 0, "explicit id");

        /* A change of the assignment reaches the program as a change of its default */
        ok(run_watch_child(current) == 0, "The listening child was not told of its new default\n");
        expect_child(L"default-id", current, 0, "reassigned");
        expect_child(L"default-id", other, 1, "reassigned");

        /* The capture flow is kept apart */
        ok(MMDevAppRoutingWrite(eCapture, child_path, other) == ERROR_SUCCESS, "The capture assignment was not written\n");
        expect_child(L"default-id", current, 0, "capture assigned");
        ok(MMDevAppRoutingClear(eCapture, child_path) == ERROR_SUCCESS, "The capture assignment was not cleared\n");

        /* An assigned device that cannot be used leaves the program on the default, and takes it back when it is active again.
         * The state the driver reports overwrites any other stored one at the next enumeration; disabled is the one
         * stored state that stays, so it stands in for a device that is gone */
        ok(MMDevAppRoutingWrite(eRender, child_path, other) == ERROR_SUCCESS, "The assignment was not written\n");
        if (!set_endpoint_state(other, DEVICE_STATE_DISABLED))
            skip("The state of the endpoint cannot be written without administrator rights\n");
        else
        {
            expect_child(L"default-id", current, 0, "assigned device disabled");
            set_endpoint_state(other, DEVICE_STATE_ACTIVE);
            expect_child(L"default-id", other, 0, "assigned device active again");
        }

        /* Clearing the assignment returns the program to the default */
        ok(MMDevAppRoutingClear(eRender, child_path) == ERROR_SUCCESS, "The assignment was not cleared\n");
        expect_child(L"default-id", current, 0, "cleared");
    }
    IMMDeviceEnumerator_Release(enumerator);
    CoUninitialize();
}
