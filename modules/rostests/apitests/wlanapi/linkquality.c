/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The signal strength a connected interface reports comes from the adapter's
 *              link quality indication, in the BSS list and in the interface's own RSSI
 * COPYRIGHT:   Copyright 2026 LiberNT contributors
 */
#include <apitest.h>
#include <winreg.h>
#include <winuser.h>
#include <wlanapi.h>
#include <setupapi.h>
#include "vwifi.h"

/* vwifi's "ReactOS-Open": -40 dBm (engine.c); its "ReactOS-Lost": -60 dBm.  The BSS list's
 * uLinkQuality is the service's own mapping of the adapter's RSSI (2 * (rssi + 100), capped
 * at 100: scan.c WlanSvcRssiToQuality), so the strongest BSS is full scale by design and a
 * weaker one is not.  The connected interface's RSSI comes from the adapter's link quality
 * indication instead: nwifi maps a quality q back to CurrentRssi = -100 + q / 2 (msm.c) and
 * the service to 2 * (rssi + 100). */
#define OPEN_RSSI       (-40)
#define OPEN_QUALITY    90
#define OPEN_CURRENT    (-55)
#define LOST_RSSI       (-60)
#define LOST_QUALITY    80

static const WCHAR OpenProfileXml[] =
    L"<?xml version=\"1.0\"?>"
    L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
    L"<name>ReactOS-Open</name>"
    L"<SSIDConfig><SSID><name>ReactOS-Open</name></SSIDConfig>"
    L"<connectionType>ESS</connectionType><connectionMode>manual</connectionMode>"
    L"<MSM><security><authEncryption><authentication>open</authentication>"
    L"<encryption>none</encryption><useOneX>false</useOneX></authEncryption></security></MSM>"
    L"</WLANProfile>";

static BOOL
SsidIs(const DOT11_SSID *Ssid, const char *Name)
{
    size_t Length = strlen(Name);
    return Ssid->uSSIDLength == Length && memcmp(Ssid->ucSSID, Name, Length) == 0;
}

static DWORD
QueryRssi(HANDLE Client, const GUID *Interface, PLONG Rssi)
{
    DWORD Size = 0;
    LONG *Data = NULL;
    DWORD Error;

    Error = WlanQueryInterface(Client, Interface, wlan_intf_opcode_rssi, NULL,
                               &Size, (PVOID *)&Data, NULL);
    if (Error == ERROR_SUCCESS && Data != NULL && Size >= sizeof(LONG))
        *Rssi = *Data;
    if (Data != NULL)
        WlanFreeMemory(Data);
    return Error;
}

/* The RSSI a connected interface reports, once the link quality indication has
 * gone through nwifi and the service; -128 while nothing real has arrived. */
static LONG
WaitRealRssi(HANDLE Client, const GUID *Interface, DWORD Ms)
{
    LONG Rssi = -128;
    DWORD Elapsed;

    for (Elapsed = 0; Elapsed < Ms; Elapsed += 100)
    {
        if (QueryRssi(Client, Interface, &Rssi) == ERROR_SUCCESS && Rssi < 0 && Rssi > -100)
            return Rssi;
        Sleep(100);
    }
    return Rssi;
}

static VOID WINAPI
ScanNotification(PWLAN_NOTIFICATION_DATA Data, PVOID Context)
{
    if (Data->NotificationSource == WLAN_NOTIFICATION_SOURCE_ACM &&
        (Data->NotificationCode == wlan_notification_acm_scan_complete ||
         Data->NotificationCode == wlan_notification_acm_scan_fail))
    {
        SetEvent((HANDLE)Context);
    }
}

static BOOL
WaitScan(HANDLE Client, const GUID *Interface)
{
    HANDLE Scanned = CreateEventW(NULL, FALSE, FALSE, NULL);
    DWORD Error;

    ok(Scanned != NULL, "CreateEventW failed: %lu\n", GetLastError());
    Error = WlanRegisterNotification(Client, WLAN_NOTIFICATION_SOURCE_ACM, FALSE, ScanNotification, Scanned, NULL, NULL);
    ok(Error == ERROR_SUCCESS, "WlanRegisterNotification failed: %lu\n", Error);
    if (Error == ERROR_SUCCESS)
    {
        Error = WlanScan(Client, Interface, NULL, NULL, NULL);
        ok(Error == ERROR_SUCCESS, "WlanScan failed: %lu\n", Error);
        if (Error == ERROR_SUCCESS)
            WaitForSingleObject(Scanned, INFINITE);
        WlanRegisterNotification(Client, WLAN_NOTIFICATION_SOURCE_NONE, FALSE, NULL, NULL, NULL, NULL);
    }
    CloseHandle(Scanned);
    return Error == ERROR_SUCCESS;
}

static void
TestLinkQuality(HANDLE Client, const GUID *Interface)
{
    PWLAN_BSS_LIST List = NULL;
    PWLAN_BSS_ENTRY Open = NULL, Lost = NULL;
    PWLAN_CONNECTION_ATTRIBUTES Attributes = NULL;
    WLAN_CONNECTION_PARAMETERS Params;
    DWORD Size = 0;
    DWORD Reason = 0;
    DWORD Error;
    ULONG i;
    LONG Rssi;

    if (!WaitScan(Client, Interface))
        return;

    /* The BSS list carries what the adapter reported for the network. */
    Error = WlanGetNetworkBssList(Client, Interface, NULL, dot11_BSS_type_any, FALSE, NULL, &List);
    ok(Error == ERROR_SUCCESS, "WlanGetNetworkBssList failed: %lu\n", Error);
    if (Error != ERROR_SUCCESS)
        return;
    for (i = 0; i < List->dwNumberOfItems; i++)
    {
        if (SsidIs(&List->wlanBssEntries[i].dot11Ssid, "ReactOS-Open"))
            Open = &List->wlanBssEntries[i];
        if (SsidIs(&List->wlanBssEntries[i].dot11Ssid, "ReactOS-Lost"))
            Lost = &List->wlanBssEntries[i];
    }
    ok(Open != NULL && Lost != NULL, "ReactOS-Open or ReactOS-Lost is not in the BSS list\n");
    if (Open == NULL || Lost == NULL)
        goto CleanupList;
    ok(Open->lRssi == OPEN_RSSI, "ReactOS-Open lists RSSI %ld, expected %d\n", Open->lRssi, OPEN_RSSI);
    ok(Open->uLinkQuality == 100, "ReactOS-Open lists link quality %lu, expected the full scale for %d dBm\n",
       Open->uLinkQuality, OPEN_RSSI);
    ok(Lost->lRssi == LOST_RSSI, "ReactOS-Lost lists RSSI %ld, expected %d\n", Lost->lRssi, LOST_RSSI);
    ok(Lost->uLinkQuality == LOST_QUALITY, "ReactOS-Lost lists link quality %lu, expected %d\n",
       Lost->uLinkQuality, LOST_QUALITY);
    ok(Lost->uLinkQuality > 0 && Lost->uLinkQuality < 100,
       "The BSS link quality %lu does not follow the adapter's RSSI\n", Lost->uLinkQuality);

    /* Connected: the interface's RSSI and signal quality follow the adapter's indication. */
    Error = WlanSetProfile(Client, Interface, 0, OpenProfileXml, NULL, TRUE, NULL, &Reason);
    ok(Error == ERROR_SUCCESS, "WlanSetProfile(ReactOS-Open) failed: %lu, reason %lu\n", Error, Reason);
    if (Error != ERROR_SUCCESS)
        goto CleanupList;
    ZeroMemory(&Params, sizeof(Params));
    Params.wlanConnectionMode = wlan_connection_mode_profile;
    Params.strProfile = L"ReactOS-Open";
    Params.dot11BssType = dot11_BSS_type_infrastructure;
    Error = WlanConnect(Client, Interface, &Params, NULL);
    ok(Error == ERROR_SUCCESS, "WlanConnect(ReactOS-Open) failed: %lu\n", Error);
    if (Error != ERROR_SUCCESS)
        goto CleanupProfile;

    Rssi = WaitRealRssi(Client, Interface, 5000);
    ok(Rssi == OPEN_CURRENT, "Interface RSSI %ld after connecting, expected %d from link quality %d\n",
       Rssi, OPEN_CURRENT, OPEN_QUALITY);
    ok(Rssi > -100 && Rssi < 0, "Interface RSSI %ld: the signal bars have no source\n", Rssi);

    Error = WlanQueryInterface(Client, Interface, wlan_intf_opcode_current_connection, NULL,
                               &Size, (PVOID *)&Attributes, NULL);
    ok(Error == ERROR_SUCCESS, "Querying the current connection failed: %lu\n", Error);
    if (Error == ERROR_SUCCESS && Attributes != NULL)
    {
        ok(Attributes->isState == wlan_interface_state_connected, "isState %d\n", Attributes->isState);
        ok(Attributes->wlanAssociationAttributes.wlanSignalQuality == OPEN_QUALITY,
           "Signal quality %lu, expected %d\n",
           Attributes->wlanAssociationAttributes.wlanSignalQuality, OPEN_QUALITY);
        ok(Attributes->wlanAssociationAttributes.wlanSignalQuality < 100,
           "Signal quality %lu: stuck at the full-scale value\n",
           Attributes->wlanAssociationAttributes.wlanSignalQuality);
    }
    if (Attributes != NULL)
        WlanFreeMemory(Attributes);

    WlanDisconnect(Client, Interface, NULL);
CleanupProfile:
    WlanDeleteProfile(Client, Interface, L"ReactOS-Open", NULL);
CleanupList:
    WlanFreeMemory(List);
}

START_TEST(WlanLinkQuality)
{
    SP_DEVINFO_DATA Device;
    HDEVINFO Devices = INVALID_HANDLE_VALUE;
    DWORD NegotiatedVersion;
    HANDLE Client;
    GUID Interface;
    DWORD Error;

    Error = WlanOpenHandle(WLAN_API_VERSION_2_0, NULL, &NegotiatedVersion, &Client);
    if (Error == ERROR_SERVICE_NOT_ACTIVE)
    {
        skip("WlanSvc is not running\n");
        return;
    }
    ok(Error == ERROR_SUCCESS, "WlanOpenHandle failed: %lu\n", Error);
    if (Error != ERROR_SUCCESS)
        return;
    if (InstallVwifi(&Devices, &Device))
    {
        if (WaitInterface(Client, Devices, &Device, &Interface))
            TestLinkQuality(Client, &Interface);
        else
            skip("Wireless interface never appeared\n");
        RemoveVwifi(Devices, &Device);
    }
    else
        skip("Could not install the vwifi adapter\n");
    WlanCloseHandle(Client, NULL);
}
