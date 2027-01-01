/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Test the device instance that SetupDiCreateDeviceInfo generates for a device name
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>

#include <windows.h>
#include <setupapi.h>
#include <cfgmgr32.h>

static const GUID SystemClass = { 0x4d36e97d, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };

static
VOID
RemoveDevice(LPCWSTR InstanceId)
{
    SP_DEVINFO_DATA Data;
    HDEVINFO Set;

    Set = SetupDiCreateDeviceInfoList(NULL, NULL);
    if (Set == INVALID_HANDLE_VALUE)
        return;
    Data.cbSize = sizeof(Data);
    if (SetupDiOpenDeviceInfoW(Set, InstanceId, NULL, 0, &Data))
        SetupDiCallClassInstaller(DIF_REMOVE, Set, &Data);
    SetupDiDestroyDeviceInfoList(Set);
}

/* The enumerator of the name stays; a bare name is a device of ROOT */
static
VOID
CheckGenerated(LPCWSTR Name, LPCWSTR Enumerator, ULONG Line)
{
    SP_DEVINFO_DATA Data;
    WCHAR InstanceId[MAX_DEVICE_ID_LEN];
    HDEVINFO Set;

    Set = SetupDiCreateDeviceInfoList(NULL, NULL);
    ok_(__FILE__, Line)(Set != INVALID_HANDLE_VALUE, "SetupDiCreateDeviceInfoList failed: %lu\n", GetLastError());
    if (Set == INVALID_HANDLE_VALUE)
        return;
    Data.cbSize = sizeof(Data);
    if (!SetupDiCreateDeviceInfoW(Set, Name, &SystemClass, NULL, NULL, DICD_GENERATE_ID, &Data))
    {
        ok_(__FILE__, Line)(FALSE, "SetupDiCreateDeviceInfoW(%ls) failed: %lu\n", Name, GetLastError());
        SetupDiDestroyDeviceInfoList(Set);
        return;
    }
    if (SetupDiGetDeviceInstanceIdW(Set, &Data, InstanceId, ARRAYSIZE(InstanceId), NULL))
    {
        SIZE_T Length = wcslen(Enumerator);
        ok_(__FILE__, Line)(!_wcsnicmp(InstanceId, Enumerator, Length) && InstanceId[Length] == L'\\',
                            "%ls generated %ls, expected under %ls\\\n", Name, InstanceId, Enumerator);
        RemoveDevice(InstanceId);
    }
    else
    {
        ok_(__FILE__, Line)(FALSE, "no instance id for %ls: %lu\n", Name, GetLastError());
    }
    SetupDiDestroyDeviceInfoList(Set);
}

START_TEST(GeneratedInstanceId)
{
    CheckGenerated(L"ROOT\\LNTGENID", L"ROOT\\LNTGENID", __LINE__);
    CheckGenerated(L"LNTGENID_BARE", L"ROOT\\LNTGENID_BARE", __LINE__);
}
