/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The drives of the shell's host tests: N: belongs to a server, all others to this computer
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

WINBASEAPI DWORD WINAPI QueryDosDeviceW(LPCWSTR Device, LPWSTR Target, DWORD Count)
{
    PCWSTR Name = Device[0] == L'N' ? L"\\Device\\LanmanRedirector\\;N:0\\server\\share" : L"\\Device\\HarddiskVolume1";

    StringCchCopyW(Target, Count, Name);
    return (DWORD)wcslen(Name) + 2;
}
