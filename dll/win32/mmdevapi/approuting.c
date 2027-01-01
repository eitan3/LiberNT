/*
 * PROJECT:     LiberNT Core Audio
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The endpoint the user assigned to this program, ahead of the default of every other
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define COBJMACROS
#include <stdlib.h>
#include <windef.h>
#include <winbase.h>
#include <winreg.h>
#include <mmdeviceapi.h>

#include <libernt/audiodevrouting.h>

#include "endpoint.h"

static INIT_ONCE own_program_once = INIT_ONCE_STATIC_INIT;
static WCHAR own_program[MAX_PATH];

static BOOL CALLBACK find_own_program(INIT_ONCE *once, void *parameter, void **context)
{
    WCHAR path[MAX_PATH];
    DWORD length;

    UNREFERENCED_PARAMETER(once);
    UNREFERENCED_PARAMETER(parameter);
    UNREFERENCED_PARAMETER(context);
    length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path))
        return FALSE;
    MMDevAppRoutingName(path, own_program, ARRAYSIZE(own_program));
    return TRUE;
}

BOOL endpoint_get_app_override(EDataFlow flow, struct endpoint *endpoint)
{
    WCHAR id[ENDPOINT_ID_LENGTH];

    if (!InitOnceExecuteOnce(&own_program_once, find_own_program, NULL, NULL))
        return FALSE;
    if (MMDevAppRoutingRead(flow, own_program, id, ARRAYSIZE(id)) != ERROR_SUCCESS)
        return FALSE;
    if (!endpoint_parse_id(id, endpoint) || endpoint->flow != flow)
        return FALSE;
    return endpoint_get_state(endpoint) == DEVICE_STATE_ACTIVE;
}
