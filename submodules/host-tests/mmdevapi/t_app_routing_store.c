/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The store of the endpoints assigned to a program keeps one value per program and flow, named after the program
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include <stdio.h>
#include <string.h>
#include <windef.h>
#include <winbase.h>
#include <winreg.h>
#include <mmdeviceapi.h>

#include <hostwinreg.h>
#include <libernt/audiodevrouting.h>

#define PROGRAM_A L"C:\\Programs\\Player\\player.exe"
#define PROGRAM_B L"C:\\Programs\\Recorder.exe"
#define RENDER_ID L"{0.0.0.00000000}.{11111111-2222-3333-4444-555555555555}"
#define CAPTURE_ID L"{0.0.1.00000000}.{66666666-7777-8888-9999-aaaaaaaaaaaa}"

static int checks, failures;
static WCHAR long_path[MAX_PATH];
static BOOL long_known;

#define CHECK(condition) do { checks++; if (!(condition)) { failures++; printf("%d: %s\n", __LINE__, #condition); } } while (0)

DWORD WINAPI GetLongPathNameW(LPCWSTR path, LPWSTR text, DWORD size)
{
    if (!long_known)
    {
        text[0] = 0;
        return 0;
    }
    lstrcpynW(text, long_path, (int)size);
    return lstrlenW(text);
}

/* The values of a key in the order they were made */
LONG WINAPI RegEnumValueW(HKEY Key, DWORD Index, LPWSTR Name, LPDWORD Size, LPDWORD Reserved, LPDWORD Type, LPBYTE Data,
                          LPDWORD DataSize)
{
    HOST_REG_HANDLE *Handle = HostRegHandle(Key);
    HOST_REG_VALUE *Value;

    for (Value = Handle->Key->Values; Value && Index; Value = Value->Next)
        --Index;
    if (!Value)
        return ERROR_NO_MORE_ITEMS;
    if (*Size <= (DWORD)lstrlenW(Value->Name))
        return ERROR_MORE_DATA;
    lstrcpyW(Name, Value->Name);
    *Size = lstrlenW(Name);
    if (Type)
        *Type = Value->Type;
    if (Data)
    {
        if (*DataSize < Value->Size)
            return ERROR_MORE_DATA;
        memcpy(Data, Value->Data, Value->Size);
    }
    if (DataSize)
        *DataSize = Value->Size;
    return ERROR_SUCCESS;
}

static LONG deny_creates(PCSTR call, HOST_REG_KEY *key, PCWSTR name)
{
    return !strcmp(call, "create") ? ERROR_ACCESS_DENIED : ERROR_SUCCESS;
}

static LONG deny_opens(PCSTR call, HOST_REG_KEY *key, PCWSTR name)
{
    return !strcmp(call, "open") ? ERROR_ACCESS_DENIED : ERROR_SUCCESS;
}

static void expect_read(EDataFlow flow, LPCWSTR program, const WCHAR *id)
{
    WCHAR text[128] = L"kept";
    LONG error = MMDevAppRoutingRead(flow, program, text, ARRAYSIZE(text));

    if (!id)
        CHECK(error == ERROR_FILE_NOT_FOUND);
    else
        CHECK(error == ERROR_SUCCESS && !lstrcmpW(text, id));
}

int main(void)
{
    WCHAR name[MAX_PATH], text[128];
    HKEY key;
    DWORD type, size, dword = 1;
    LONG error;

    /* The names of the store are what every reader and writer agrees on */
    CHECK(!lstrcmpW(MMDEV_APP_ROUTING_KEY, L"Software\\LiberNT\\CoreAudio\\PerAppDevices"));
    CHECK(!lstrcmpW(MMDevAppRoutingSubkey(eRender), L"Software\\LiberNT\\CoreAudio\\PerAppDevices\\Render"));
    CHECK(!lstrcmpW(MMDevAppRoutingSubkey(eCapture), L"Software\\LiberNT\\CoreAudio\\PerAppDevices\\Capture"));

    HostRegClear();
    expect_read(eRender, PROGRAM_A, NULL);
    expect_read(eCapture, PROGRAM_A, NULL);
    CHECK(MMDevAppRoutingOpen(eRender, &key) == ERROR_FILE_NOT_FOUND);
    CHECK(MMDevAppRoutingOpen(eCapture, &key) == ERROR_FILE_NOT_FOUND);
    CHECK(MMDevAppRoutingClear(eRender, PROGRAM_A) == ERROR_SUCCESS);

    /* A write makes the key; the flows and the programs are kept apart */
    CHECK(MMDevAppRoutingWrite(eRender, PROGRAM_A, RENDER_ID) == ERROR_SUCCESS);
    expect_read(eRender, PROGRAM_A, RENDER_ID);
    expect_read(eCapture, PROGRAM_A, NULL);
    expect_read(eRender, PROGRAM_B, NULL);
    CHECK(MMDevAppRoutingOpen(eRender, &key) == ERROR_SUCCESS);
    RegCloseKey(key);
    CHECK(MMDevAppRoutingOpen(eCapture, &key) == ERROR_FILE_NOT_FOUND);
    CHECK(MMDevAppRoutingWrite(eCapture, PROGRAM_A, CAPTURE_ID) == ERROR_SUCCESS);
    expect_read(eCapture, PROGRAM_A, CAPTURE_ID);
    expect_read(eRender, PROGRAM_A, RENDER_ID);
    CHECK(MMDevAppRoutingWrite(eRender, PROGRAM_B, CAPTURE_ID) == ERROR_SUCCESS);

    /* The values of a flow enumerate in the order they were made, each with its text */
    CHECK(MMDevAppRoutingOpen(eRender, &key) == ERROR_SUCCESS);
    size = ARRAYSIZE(name);
    CHECK(RegEnumValueW(key, 0, name, &size, NULL, &type, NULL, NULL) == ERROR_SUCCESS && !lstrcmpW(name, PROGRAM_A));
    CHECK(type == REG_SZ);
    size = ARRAYSIZE(text);
    type = ARRAYSIZE(name);
    CHECK(RegEnumValueW(key, 0, name, &type, NULL, NULL, (LPBYTE)text, &size) == ERROR_SUCCESS && !lstrcmpW(text, RENDER_ID));
    size = ARRAYSIZE(name);
    CHECK(RegEnumValueW(key, 1, name, &size, NULL, NULL, NULL, NULL) == ERROR_SUCCESS && !lstrcmpW(name, PROGRAM_B));
    CHECK(RegEnumValueW(key, 2, name, &size, NULL, NULL, NULL, NULL) == ERROR_NO_MORE_ITEMS);
    RegCloseKey(key);

    /* A new write replaces the program's endpoint */
    CHECK(MMDevAppRoutingWrite(eRender, PROGRAM_A, CAPTURE_ID) == ERROR_SUCCESS);
    expect_read(eRender, PROGRAM_A, CAPTURE_ID);
    CHECK(MMDevAppRoutingWrite(eRender, PROGRAM_A, RENDER_ID) == ERROR_SUCCESS);
    expect_read(eRender, PROGRAM_A, RENDER_ID);

    /* A clear removes one value and leaves the others; clearing nothing is no error */
    CHECK(MMDevAppRoutingClear(eRender, PROGRAM_A) == ERROR_SUCCESS);
    expect_read(eRender, PROGRAM_A, NULL);
    expect_read(eRender, PROGRAM_B, CAPTURE_ID);
    expect_read(eCapture, PROGRAM_A, CAPTURE_ID);
    CHECK(MMDevAppRoutingClear(eRender, PROGRAM_A) == ERROR_SUCCESS);
    CHECK(MMDevAppRoutingClear(eCapture, L"C:\\Never.exe") == ERROR_SUCCESS);
    CHECK(MMDevAppRoutingWrite(eRender, PROGRAM_B, NULL) == ERROR_SUCCESS);
    expect_read(eRender, PROGRAM_B, NULL);
    HostRegClear();

    /* The name of the program ignores case, in the value and in the key */
    CHECK(MMDevAppRoutingWrite(eRender, L"c:\\programs\\PLAYER.exe", RENDER_ID) == ERROR_SUCCESS);
    expect_read(eRender, L"C:\\Programs\\player.EXE", RENDER_ID);
    CHECK(MMDevAppRoutingRead(eRender, L"C:\\Programs\\player.exe", text, 1) == ERROR_MORE_DATA);
    CHECK(MMDevAppRoutingRead(eRender, L"C:\\Programs\\player.exe", text, 0) == ERROR_MORE_DATA);
    HostRegClear();

    /* Data of another type is no assignment */
    HostRegSet(HKEY_CURRENT_USER, MMDEV_APP_ROUTING_KEY L"\\Render", PROGRAM_A, REG_DWORD, &dword, sizeof(dword));
    expect_read(eRender, PROGRAM_A, NULL);

    /* A denied write or open is reported, not taken for success */
    HostRegHook = deny_creates;
    CHECK(MMDevAppRoutingWrite(eRender, PROGRAM_A, RENDER_ID) == ERROR_ACCESS_DENIED);
    HostRegHook = deny_opens;
    CHECK(MMDevAppRoutingClear(eRender, PROGRAM_A) == ERROR_ACCESS_DENIED);
    CHECK(MMDevAppRoutingOpen(eRender, &key) == ERROR_ACCESS_DENIED);
    HostRegHook = NULL;
    HostRegClear();

    /* A program is named by the long form of its path, or by its path when the file is gone */
    lstrcpyW(long_path, L"C:\\Program Files\\Long Name\\app.exe");
    long_known = TRUE;
    MMDevAppRoutingName(L"C:\\PROGRA~1\\LONGNA~1\\app.exe", name, ARRAYSIZE(name));
    CHECK(!lstrcmpW(name, long_path));
    MMDevAppRoutingName(L"C:\\PROGRA~1\\LONGNA~1\\app.exe", name, 8);
    CHECK(!lstrcmpW(name, L"C:\\Prog"));
    long_known = FALSE;
    MMDevAppRoutingName(L"C:\\PROGRA~1\\LONGNA~1\\app.exe", name, ARRAYSIZE(name));
    CHECK(!lstrcmpW(name, L"C:\\PROGRA~1\\LONGNA~1\\app.exe"));
    MMDevAppRoutingName(L"C:\\PROGRA~1\\LONGNA~1\\app.exe", name, 8);
    CHECK(!lstrcmpW(name, L"C:\\PROG"));

    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
