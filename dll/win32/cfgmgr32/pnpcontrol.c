/*
 * PROJECT:     LiberNT Configuration Manager
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Device interface lists read from the PnP manager
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#define WIN32_NO_STATUS
#include <windef.h>
#include <winbase.h>
#include <winreg.h>
#include <cfgmgr32.h>
#define NTOS_MODE_USER
#include <ndk/cmfuncs.h>
#include <ndk/rtlfuncs.h>

PWSTR
CfgmgrGetPresentInterfaceList(
    _In_ GUID *InterfaceGuid)
{
    PLUGPLAY_CONTROL_INTERFACE_DEVICE_LIST_DATA Data;
    ULONG Allocated;
    PWSTR List;
    NTSTATUS Status;

    RtlInitUnicodeString(&Data.DeviceInstance, NULL);
    Data.FilterGuid = InterfaceGuid;
    Data.Flags = CM_GET_DEVICE_INTERFACE_LIST_PRESENT;
    Data.Buffer = NULL;
    Data.BufferSize = 0;

    Status = NtPlugPlayControl(PlugPlayControlGetInterfaceDeviceList, &Data, sizeof(Data));
    if (!NT_SUCCESS(Status) || Data.BufferSize == 0)
        return NULL;

    for (;;)
    {
        Allocated = Data.BufferSize + MAX_PATH;
        List = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (Allocated + 2) * sizeof(WCHAR));
        if (List == NULL)
            return NULL;

        Data.Buffer = List;
        Data.BufferSize = Allocated;
        Status = NtPlugPlayControl(PlugPlayControlGetInterfaceDeviceList, &Data, sizeof(Data));
        if (!NT_SUCCESS(Status))
        {
            HeapFree(GetProcessHeap(), 0, List);
            return NULL;
        }
        if (Data.BufferSize <= Allocated)
            return List;

        HeapFree(GetProcessHeap(), 0, List);
    }
}
