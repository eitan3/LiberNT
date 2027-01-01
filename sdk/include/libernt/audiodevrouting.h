/*
 * PROJECT:     LiberNT header
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The output and input endpoints the current user assigned to one program
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

#include <mmdeviceapi.h>
#include <winbase.h>
#include <winreg.h>
#include <string.h>

/* One value for each program, named after the path of its image; its data is the id of the endpoint */
#define MMDEV_APP_ROUTING_KEY L"Software\\LiberNT\\CoreAudio\\PerAppDevices"

static __inline LPCWSTR
MMDevAppRoutingSubkey(EDataFlow Flow)
{
    return Flow == eCapture ? MMDEV_APP_ROUTING_KEY L"\\Capture" : MMDEV_APP_ROUTING_KEY L"\\Render";
}

/* The name of a program in the store: the long form of the path of its image, or the path itself when the file is gone */
static __inline void
MMDevAppRoutingName(LPCWSTR Path, WCHAR *Name, SIZE_T Chars)
{
    DWORD Length = GetLongPathNameW(Path, Name, (DWORD)Chars);
    SIZE_T i;

    if (Length && Length < Chars)
        return;
    for (i = 0; Path[i] && i + 1 < Chars; i++)
        Name[i] = Path[i];
    Name[i] = 0;
}

/* The endpoint assigned to the program for that flow; ERROR_FILE_NOT_FOUND when the program follows the default,
 * ERROR_MORE_DATA when the stored text does not fit */
static __inline LONG
MMDevAppRoutingRead(EDataFlow Flow, LPCWSTR Program, WCHAR *Id, SIZE_T Chars)
{
    DWORD Size = (DWORD)(Chars * sizeof(WCHAR));
    LONG Error;

    if (!Chars)
        return ERROR_MORE_DATA;
    Error = RegGetValueW(HKEY_CURRENT_USER, MMDevAppRoutingSubkey(Flow), Program, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
                         NULL, Id, &Size);
    return Error == ERROR_SUCCESS || Error == ERROR_MORE_DATA ? Error : ERROR_FILE_NOT_FOUND;
}

/* Returns the program to the default of that flow */
static __inline LONG
MMDevAppRoutingClear(EDataFlow Flow, LPCWSTR Program)
{
    HKEY Key;
    LONG Error;

    Error = RegOpenKeyExW(HKEY_CURRENT_USER, MMDevAppRoutingSubkey(Flow), 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &Key);
    if (Error != ERROR_SUCCESS)
        return Error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : Error;
    Error = RegDeleteValueW(Key, Program);
    RegCloseKey(Key);
    return Error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : Error;
}

/* Assigns the endpoint to the program; a NULL Id returns the program to the default */
static __inline LONG
MMDevAppRoutingWrite(EDataFlow Flow, LPCWSTR Program, LPCWSTR Id)
{
    HKEY Key;
    LONG Error;

    if (!Id)
        return MMDevAppRoutingClear(Flow, Program);
    Error = RegCreateKeyExW(HKEY_CURRENT_USER, MMDevAppRoutingSubkey(Flow), 0, NULL, 0, KEY_SET_VALUE | KEY_WOW64_64KEY,
                            NULL, &Key, NULL);
    if (Error != ERROR_SUCCESS)
        return Error;
    Error = RegSetValueExW(Key, Program, 0, REG_SZ, (const BYTE *)Id, (DWORD)((wcslen(Id) + 1) * sizeof(WCHAR)));
    RegCloseKey(Key);
    return Error;
}

/* The assignments of that flow, for a page that lists or changes them; ERROR_FILE_NOT_FOUND when none was ever made */
static __inline LONG
MMDevAppRoutingOpen(EDataFlow Flow, HKEY *Key)
{
    return RegOpenKeyExW(HKEY_CURRENT_USER, MMDevAppRoutingSubkey(Flow), 0,
                         KEY_QUERY_VALUE | KEY_SET_VALUE | KEY_WOW64_64KEY, Key);
}
