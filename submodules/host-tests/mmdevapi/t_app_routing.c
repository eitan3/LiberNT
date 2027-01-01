/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The default endpoint of a program is the one assigned to it while that endpoint is active
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#define COBJMACROS
#include <stdio.h>
#include <stdlib.h>
#include <windef.h>
#include <winbase.h>
#include <wingdi.h>
#include <winreg.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <initguid.h>
#include <objbase.h>
#include <propsys.h>
#include <mmdeviceapi.h>
#include <ks.h>
#include <ksmedia.h>

#include <hostwinreg.h>
#include <libernt/audiodevrouting.h>

#include "endpoint.h"
#include "ksdevice.h"

#define RENDERERS 3
#define CAPTURES 2
#define OWN_PROGRAM L"C:\\Programs\\Player\\player.exe"
#define PREFERRED_KEY L"Software\\Wine\\Drivers\\wdmaud.drv"

static DWORD states[2][RENDERERS];
static GUID renderers[RENDERERS], captures[RENDERERS];
static WCHAR ids[2][RENDERERS][ENDPOINT_ID_LENGTH];
static DWORD chosen;
static UINT creations;
static WCHAR own_path[MAX_PATH] = OWN_PROGRAM;
static IMMDeviceEnumerator *enumerator;

static int checks, failures;

#define CHECK(condition) do { checks++; if (!(condition)) { failures++; printf("%d: %s\n", __LINE__, #condition); } } while (0)

/* The devices: three renderers and two capture devices, each with a state the test sets */
void ks_refresh_endpoints(void) {}
BOOL ks_interfaces_changed(void) { return FALSE; }

UINT ks_endpoint_count(EDataFlow flow)
{
    return flow == eRender ? RENDERERS : CAPTURES;
}

BOOL ks_endpoint_id(EDataFlow flow, DWORD index, char *id, size_t size)
{
    if (index >= ks_endpoint_count(flow))
        return FALSE;
    snprintf(id, size, "%s%lu", flow == eRender ? "render" : "capture", (unsigned long)index);
    return TRUE;
}

DWORD ks_endpoint_state(EDataFlow flow, DWORD index) { return states[flow][index]; }
WCHAR *ks_wave_filter(EDataFlow flow, DWORD index, ULONG *pin) { return NULL; }

WCHAR *ks_connector_filter(EDataFlow flow, DWORD index, ULONG *pin)
{
    *pin = 1;
    return calloc(8, sizeof(WCHAR));
}

BOOL ks_endpoint_name(EDataFlow flow, DWORD index, WCHAR *name, UINT length) { return FALSE; }
BOOL ks_default_format(EDataFlow flow, DWORD index, WAVEFORMATEXTENSIBLE *format) { return FALSE; }
HANDLE ks_open_filter(const WCHAR *path) { return (HANDLE)1; }

BOOL ks_ioctl(HANDLE object, DWORD code, void *input, DWORD input_size, void *output, DWORD output_size, DWORD *returned)
{
    *returned = 0;
    return FALSE;
}

/* The objects */
HRESULT device_create(const struct endpoint *endpoint, IMMDevice **device)
{
    chosen = endpoint->guid.Data1;
    creations++;
    *device = (IMMDevice *)(ULONG_PTR)1;
    return S_OK;
}

HRESULT device_collection_create(EDataFlow flow, DWORD states, IMMDeviceCollection **collection) { return E_NOTIMPL; }
HRESULT property_read(HKEY key, const PROPERTYKEY *property, PROPVARIANT *value) { return E_FAIL; }
HRESULT property_write(HKEY key, const PROPERTYKEY *property, const PROPVARIANT *value) { return E_FAIL; }
HRESULT WINAPI PropVariantClear(PROPVARIANT *value) { return S_OK; }
BOOL WINAPI CloseHandle(HANDLE handle) { return TRUE; }
void WINAPI AcquireSRWLockExclusive(PSRWLOCK lock) {}
void WINAPI ReleaseSRWLockExclusive(PSRWLOCK lock) {}
void WINAPI AcquireSRWLockShared(PSRWLOCK lock) {}
void WINAPI ReleaseSRWLockShared(PSRWLOCK lock) {}

BOOL WINAPI InitOnceExecuteOnce(INIT_ONCE *once, PINIT_ONCE_FN function, PVOID parameter, LPVOID *context)
{
    if (once->Ptr)
        return TRUE;
    if (!function(once, parameter, context))
        return FALSE;
    once->Ptr = (PVOID)1;
    return TRUE;
}

/* The program of this process */
DWORD WINAPI GetModuleFileNameW(HMODULE module, LPWSTR path, DWORD size)
{
    HOST_CHECK(module == NULL);
    lstrcpynW(path, own_path, (int)size);
    return lstrlenW(path);
}

DWORD WINAPI GetLongPathNameW(LPCWSTR path, LPWSTR text, DWORD size)
{
    lstrcpynW(text, path, (int)size);
    return lstrlenW(text);
}

/* The identifiers, as the system writes and reads them */
static void put_hex(WCHAR **text, unsigned value, int digits)
{
    int i;

    for (i = digits - 1; i >= 0; i--)
        *(*text)++ = L"0123456789ABCDEF"[(value >> (i * 4)) & 0xf];
}

int WINAPI StringFromGUID2(REFGUID guid, LPOLESTR text, int size)
{
    WCHAR *out = text;
    int i;

    if (size < 39)
        return 0;
    *out++ = L'{';
    put_hex(&out, guid->Data1, 8);
    *out++ = L'-';
    put_hex(&out, guid->Data2, 4);
    *out++ = L'-';
    put_hex(&out, guid->Data3, 4);
    *out++ = L'-';
    put_hex(&out, (guid->Data4[0] << 8) | guid->Data4[1], 4);
    *out++ = L'-';
    for (i = 1; i <= 3; i++)
        put_hex(&out, (guid->Data4[2 * i] << 8) | guid->Data4[2 * i + 1], 4);
    *out++ = L'}';
    *out = 0;
    return 39;
}

static BOOL take_hex(LPCWSTR *text, unsigned *value, int digits)
{
    int i, digit;

    *value = 0;
    for (i = 0; i < digits; i++)
    {
        WCHAR c = *(*text)++;

        digit = c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 :
                 c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1;
        if (digit < 0)
            return FALSE;
        *value = (*value << 4) | (unsigned)digit;
    }
    return TRUE;
}

HRESULT WINAPI CLSIDFromString(LPCWSTR text, CLSID *guid)
{
    unsigned value;
    int i;

    if (!text || lstrlenW(text) != 38 || text[0] != L'{' || text[37] != L'}')
        return CO_E_CLASSSTRING;
    text++;
    if (!take_hex(&text, &value, 8))
        return CO_E_CLASSSTRING;
    guid->Data1 = value;
    if (*text++ != L'-' || !take_hex(&text, &value, 4))
        return CO_E_CLASSSTRING;
    guid->Data2 = (unsigned short)value;
    if (*text++ != L'-' || !take_hex(&text, &value, 4))
        return CO_E_CLASSSTRING;
    guid->Data3 = (unsigned short)value;
    if (*text++ != L'-' || !take_hex(&text, &value, 4))
        return CO_E_CLASSSTRING;
    guid->Data4[0] = (BYTE)(value >> 8);
    guid->Data4[1] = (BYTE)value;
    if (*text++ != L'-')
        return CO_E_CLASSSTRING;
    for (i = 1; i <= 3; i++)
    {
        if (!take_hex(&text, &value, 4))
            return CO_E_CLASSSTRING;
        guid->Data4[2 * i] = (BYTE)(value >> 8);
        guid->Data4[2 * i + 1] = (BYTE)value;
    }
    return S_OK;
}

/* The endpoint the enumerator hands out for a default request */
static HRESULT pick(EDataFlow flow, ERole role, DWORD *device)
{
    IMMDevice *handed = NULL;
    HRESULT hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, flow, role, &handed);

    *device = chosen;
    return hr;
}

/* One default request that hands out the given device and makes exactly one device object */
static BOOL lands(EDataFlow flow, ERole role, DWORD device, UINT *before)
{
    DWORD got;
    BOOL ok = pick(flow, role, &got) == S_OK && got == device && creations == *before + 1;

    *before += 1;
    return ok;
}

/* A device changes state as the audio service sees it: the look at the device and the stored state agree */
static void set_state(EDataFlow flow, DWORD index, DWORD state)
{
    struct endpoint endpoint;
    HKEY key;

    states[flow][index] = state;
    endpoint.flow = flow;
    endpoint.guid = flow == eRender ? renderers[index] : captures[index];
    if (state == DEVICE_STATE_NOTPRESENT || FAILED(endpoint_open_key(&endpoint, NULL, KEY_SET_VALUE, &key)))
        return;
    CHECK(RegSetValueExW(key, L"DeviceState", 0, REG_DWORD, (BYTE *)&state, sizeof(state)) == ERROR_SUCCESS);
    RegCloseKey(key);
}

static void assign(EDataFlow flow, LPCWSTR program, const WCHAR *id)
{
    CHECK(MMDevAppRoutingWrite(flow, program, id) == ERROR_SUCCESS);
}

/* Every role of a flow resolves to the same device */
static void expect_flow(EDataFlow flow, DWORD device, UINT *before)
{
    static const ERole roles[] = { eConsole, eMultimedia, eCommunications };
    UINT i;

    for (i = 0; i < ARRAYSIZE(roles); i++)
        CHECK(lands(flow, roles[i], device, before));
}

int main(void)
{
    struct endpoint endpoint;
    IMMDevice *device;
    WCHAR text[ENDPOINT_ID_LENGTH];
    DWORD dword = 1;
    UINT before = 0;
    int i;

    for (i = 0; i < RENDERERS; i++)
    {
        CHECK(endpoint_device_guid(eRender, i, &renderers[i]));
        states[eRender][i] = DEVICE_STATE_ACTIVE;
        endpoint.flow = eRender;
        endpoint.guid = renderers[i];
        endpoint_format_id(&endpoint, ids[eRender][i]);
        CHECK(lstrlenW(ids[eRender][i]) == ENDPOINT_ID_LENGTH - 1 && !wcsncmp(ids[eRender][i], L"{0.0.0.00000000}.", 17));
        CHECK(endpoint_parse_id(ids[eRender][i], &endpoint) && endpoint.flow == eRender && IsEqualGUID(&endpoint.guid, &renderers[i]));
    }
    for (i = 0; i < CAPTURES; i++)
    {
        CHECK(endpoint_device_guid(eCapture, i, &captures[i]));
        states[eCapture][i] = DEVICE_STATE_ACTIVE;
        endpoint.flow = eCapture;
        endpoint.guid = captures[i];
        endpoint_format_id(&endpoint, ids[eCapture][i]);
        CHECK(endpoint_parse_id(ids[eCapture][i], &endpoint) && endpoint.flow == eCapture && IsEqualGUID(&endpoint.guid, &captures[i]));
    }
    for (i = 1; i < RENDERERS; i++)
        CHECK(!IsEqualGUID(&renderers[0], &renderers[i]) && !IsEqualGUID(&renderers[i], &captures[0]));
    CHECK(!IsEqualGUID(&captures[0], &captures[1]));

    HostRegClear();
    CHECK(enumerator_create(&IID_IMMDeviceEnumerator, (void **)&enumerator) == S_OK);

    /* Without an assignment the first device of the flow is the default */
    expect_flow(eRender, renderers[0].Data1, &before);
    CHECK(lands(eCapture, eConsole, captures[0].Data1, &before));
    CHECK(lands(eCapture, eCommunications, captures[0].Data1, &before));

    /* The assigned device is the default of its program, for every role of the flow and nothing else */
    assign(eRender, OWN_PROGRAM, ids[eRender][1]);
    expect_flow(eRender, renderers[1].Data1, &before);
    CHECK(lands(eCapture, eConsole, captures[0].Data1, &before));

    /* An assigned device that is not active leaves the program on the default */
    set_state(eRender, 1, DEVICE_STATE_UNPLUGGED);
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    set_state(eRender, 1, DEVICE_STATE_NOTPRESENT);
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    set_state(eRender, 1, DEVICE_STATE_DISABLED);
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    set_state(eRender, 1, DEVICE_STATE_ACTIVE);
    CHECK(lands(eRender, eConsole, renderers[1].Data1, &before));

    /* An id of the other flow, a malformed id or data of another type is no assignment */
    assign(eRender, OWN_PROGRAM, ids[eCapture][0]);
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    assign(eRender, OWN_PROGRAM, L"{0.0.0.00000000}.zzzzzzzz-zzzz-zzzz-zzzz-zzzzzzzzzzzz");
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    assign(eRender, OWN_PROGRAM, L"{0.0.0.00000000}.{not-a-guid-xxxxxxxxxxxxxxxxxxxxx");
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    assign(eRender, OWN_PROGRAM, L"bogus");
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    HostRegSet(HKEY_CURRENT_USER, MMDEV_APP_ROUTING_KEY L"\\Render", OWN_PROGRAM, REG_DWORD, &dword, sizeof(dword));
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    HostRegClear();

    /* The assignment of another program is not ours */
    assign(eRender, L"C:\\Other.exe", ids[eRender][2]);
    CHECK(lands(eRender, eConsole, renderers[0].Data1, &before));
    HostRegClear();

    /* The name of the program does not depend on case */
    assign(eRender, L"c:\\programs\\player\\PLAYER.exe", ids[eRender][2]);
    CHECK(lands(eRender, eConsole, renderers[2].Data1, &before));

    /* The preferred default of everyone comes after the assignment */
    HostRegSetString(HKEY_CURRENT_USER, PREFERRED_KEY, L"DefaultOutput", ids[eRender][1]);
    CHECK(lands(eRender, eConsole, renderers[2].Data1, &before));
    set_state(eRender, 2, DEVICE_STATE_UNPLUGGED);
    CHECK(lands(eRender, eConsole, renderers[1].Data1, &before));
    set_state(eRender, 2, DEVICE_STATE_ACTIVE);
    CHECK(MMDevAppRoutingClear(eRender, OWN_PROGRAM) == ERROR_SUCCESS);
    CHECK(lands(eRender, eConsole, renderers[1].Data1, &before));
    assign(eRender, OWN_PROGRAM, ids[eRender][2]);
    CHECK(MMDevAppRoutingWrite(eRender, OWN_PROGRAM, NULL) == ERROR_SUCCESS);
    CHECK(lands(eRender, eConsole, renderers[1].Data1, &before));
    HostRegClear();

    /* A device asked for by its id is never redirected */
    assign(eRender, OWN_PROGRAM, ids[eRender][1]);
    CHECK(IMMDeviceEnumerator_GetDevice(enumerator, ids[eRender][0], &device) == S_OK && chosen == renderers[0].Data1);
    CHECK(IMMDeviceEnumerator_GetDevice(enumerator, ids[eRender][2], &device) == S_OK && chosen == renderers[2].Data1);
    CHECK(IMMDeviceEnumerator_GetDevice(enumerator, ids[eCapture][0], &device) == S_OK && chosen == captures[0].Data1);
    before = creations;
    CHECK(lands(eRender, eConsole, renderers[1].Data1, &before));

    /* A guid under the prefix of the other flow names no device */
    lstrcpyW(text, L"{0.0.1.00000000}.");
    lstrcpynW(text + 17, ids[eRender][0] + 17, ENDPOINT_ID_LENGTH - 17);
    CHECK(IMMDeviceEnumerator_GetDevice(enumerator, text, &device) == E_NOTFOUND);
    CHECK(IMMDeviceEnumerator_GetDevice(enumerator, L"bogus", &device) == E_INVALIDARG);

    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
