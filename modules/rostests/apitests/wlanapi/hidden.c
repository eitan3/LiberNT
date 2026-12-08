/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     "Add a network manually": a hidden network by name and password, end to end
 *              on the virtual Wi-Fi; and the manual-disconnect skip rule with the disconnected
 *              network the strongest one
 * COPYRIGHT:   Copyright 2026 LiberNT contributors
 */
#include <apitest.h>
#include <winreg.h>
#include <winuser.h>
#include <wlanapi.h>
#include <setupapi.h>
#include "vwifi.h"

/* The fixture's hidden BSS (engine.c): its MAC is known to the test only. */
static const DOT11_MAC_ADDRESS HiddenBssid = { 0x02, 0x11, 0x22, 0x33, 0x44, 0xbb };

/* The profile the Settings dialog builds for "HiddenNet", WPA2-Personal: nonBroadcast
 * (SSIDConfig/nonBroadcast, the WLAN profile schema v1), connected to by the user only. */
static const WCHAR HiddenXml[] =
    L"<?xml version=\"1.0\"?>"
    L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
    L"<name>HiddenNet</name>"
    L"<SSIDConfig><SSID><name>HiddenNet</name></SSID>"
    L"<nonBroadcast>true</nonBroadcast></SSIDConfig>"
    L"<connectionType>ESS</connectionType><connectionMode>manual</connectionMode>"
    L"<MSM><security><authEncryption><authentication>WPA2PSK</authentication>"
    L"<encryption>AES</encryption><useOneX>false</useOneX></authEncryption>"
    L"<sharedKey><keyType>passPhrase</keyType><protected>false</protected>"
    L"<keyMaterial>" VWIFI_HIDDEN_KEY L"</keyMaterial></sharedKey></security></MSM>"
    L"</WLANProfile>";

static const WCHAR OpenAutoXml[] =
    L"<?xml version=\"1.0\"?>"
    L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
    L"<name>ReactOS-Open</name>"
    L"<SSIDConfig><SSID><name>ReactOS-Open</name></SSID></SSIDConfig>"
    L"<connectionType>ESS</connectionType><connectionMode>auto</connectionMode>"
    L"<MSM><security><authEncryption><authentication>open</authentication>"
    L"<encryption>none</encryption><useOneX>false</useOneX></authEncryption>"
    L"</security></MSM></WLANProfile>";

static const WCHAR RoamAutoXml[] =
    L"<?xml version=\"1.0\"?>"
    L"<WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\">"
    L"<name>ReactOS-Roam</name>"
    L"<SSIDConfig><SSID><name>ReactOS-Roam</name></SSID></SSIDConfig>"
    L"<connectionType>ESS</connectionType><connectionMode>auto</connectionMode>"
    L"<MSM><security><authEncryption><authentication>open</authentication>"
    L"<encryption>none</encryption><useOneX>false</useOneX></authEncryption>"
    L"</security></MSM></WLANProfile>";

static volatile LONG ConnComplete;
static volatile LONG ScanComplete;

static VOID WINAPI NotificationCallback(PWLAN_NOTIFICATION_DATA Data, PVOID Context)
{
    (void)Context;
    if (Data->NotificationSource != WLAN_NOTIFICATION_SOURCE_ACM)
        return;
    if (Data->NotificationCode == wlan_notification_acm_connection_complete)
        InterlockedIncrement(&ConnComplete);
    if (Data->NotificationCode == wlan_notification_acm_scan_complete)
        InterlockedIncrement(&ScanComplete);
}

static DWORD QueryConnection(HANDLE Client, const GUID *Interface, PWLAN_CONNECTION_ATTRIBUTES *Out)
{
    DWORD Size = 0;
    *Out = NULL;
    if (WlanQueryInterface(Client, Interface, wlan_intf_opcode_current_connection, NULL,
                           &Size, (PVOID *)Out, NULL) != ERROR_SUCCESS)
        return wlan_interface_state_not_ready;
    return (DWORD)(*Out)->isState;
}

static DWORD QueryState(HANDLE Client, const GUID *Interface)
{
    PWLAN_CONNECTION_ATTRIBUTES Attr;
    DWORD State = QueryConnection(Client, Interface, &Attr);
    if (Attr != NULL)
        WlanFreeMemory(Attr);
    return State;
}

/* Wait for a connection-complete notification (the service's own word that the
 * association ended), then for the interface to report the state. */
static BOOL WaitConnected(HANDLE Client, const GUID *Interface, DWORD Ms)
{
    DWORD start = GetTickCount();
    while (GetTickCount() - start < Ms)
    {
        if (QueryState(Client, Interface) == wlan_interface_state_connected)
            return TRUE;
        Sleep(250);
    }
    return FALSE;
}

/* The available-network entry whose SSID is empty (a hidden BSS as the scan shows it). */
static BOOL FindHiddenEntry(HANDLE Client, const GUID *Interface, PWLAN_AVAILABLE_NETWORK Out)
{
    PWLAN_AVAILABLE_NETWORK_LIST List = NULL;
    DWORD i;
    BOOL Found = FALSE;

    if (WlanGetAvailableNetworkList(Client, Interface, 0, NULL, &List) != ERROR_SUCCESS || List == NULL)
        return FALSE;
    for (i = 0; i < List->dwNumberOfItems && !Found; i++)
    {
        if (List->Network[i].dot11Ssid.uSSIDLength == 0)
        {
            *Out = List->Network[i];
            Found = TRUE;
        }
    }
    WlanFreeMemory(List);
    return Found;
}

/* Scan (a directed scan when Ssid is given) and wait for its completion notice. */
static DWORD ScanAndWait(HANDLE Client, const GUID *Interface, PDOT11_SSID Ssid)
{
    LONG before = ScanComplete;
    DWORD start;
    DWORD Error = WlanScan(Client, Interface, Ssid, NULL, NULL);
    if (Error != ERROR_SUCCESS)
        return Error;
    start = GetTickCount();
    while (ScanComplete == before && GetTickCount() - start < 5000)
        Sleep(100);
    Sleep(500);     /* the list is rebuilt once more when the scan's results land */
    return ERROR_SUCCESS;
}

static void TestHiddenNetwork(HANDLE Client, const GUID *Interface)
{
    DOT11_SSID Ssid;
    WLAN_AVAILABLE_NETWORK Net;
    PWLAN_CONNECTION_ATTRIBUTES Attr;
    DWORD Error;
    DWORD Reason = 0;

    /* Off the air by default: no hidden BSS in a scan. */
    ZeroMemory(&Ssid, sizeof(Ssid));
    Error = ScanAndWait(Client, Interface, NULL);
    ok(Error == ERROR_SUCCESS, "WlanScan (broadcast) failed: %lu\n", Error);
    ok(!FindHiddenEntry(Client, Interface, &Net), "A hidden BSS is in range before the test put it on the air\n");

    Error = SetHiddenBss(Client, Interface, TRUE);
    ok(Error == ERROR_SUCCESS, "Putting the hidden BSS on the air failed: %lu\n", Error);
    if (Error != ERROR_SUCCESS)
        return;

    /* In range: every scan lists it, as a hidden BSS (an empty SSID). */
    Error = ScanAndWait(Client, Interface, NULL);
    ok(Error == ERROR_SUCCESS, "WlanScan (broadcast) failed: %lu\n", Error);
    ok(FindHiddenEntry(Client, Interface, &Net), "The hidden BSS is not in the list after a broadcast scan\n");

    /* The profile, by name and password. */
    Error = WlanSetProfile(Client, Interface, 0, HiddenXml, NULL, TRUE, NULL, &Reason);
    ok(Error == ERROR_SUCCESS, "Setting the nonBroadcast profile failed: %lu (reason %lu)\n", Error, Reason);
    if (Error != ERROR_SUCCESS)
        goto Off;

    /* A broadcast scan alone never marks it: the profile's network is not known to be there. */
    Error = ScanAndWait(Client, Interface, NULL);
    ok(Error == ERROR_SUCCESS, "WlanScan (broadcast) failed: %lu\n", Error);
    ok(FindHiddenEntry(Client, Interface, &Net), "The hidden BSS is not in the list after a broadcast scan\n");
    ok((Net.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) == 0,
       "A broadcast scan alone matched the hidden BSS to the profile (flags %lx)\n", Net.dwFlags);

    /* The scan the dialog issues, for the name: now the hidden BSS is the profile's. */
    Ssid.uSSIDLength = (ULONG)strlen(VWIFI_HIDDEN_SSID);
    memcpy(Ssid.ucSSID, VWIFI_HIDDEN_SSID, Ssid.uSSIDLength);
    Error = ScanAndWait(Client, Interface, &Ssid);
    ok(Error == ERROR_SUCCESS, "WlanScan for the hidden name failed: %lu\n", Error);
    ok(FindHiddenEntry(Client, Interface, &Net), "The hidden BSS is not in the list after the scan for its name\n");
    ok((Net.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE) != 0,
       "The scan for the name did not match the hidden BSS to the profile (flags %lx)\n", Net.dwFlags);
    ok(lstrcmpW(Net.strProfileName, L"HiddenNet") == 0, "The hidden BSS is shown for %ls, expected HiddenNet\n", Net.strProfileName);

    /* Connect by the profile: the service passes the SSID (and the BSSID the scan found)
     * down, the miniport probes for the name, the hidden BSS answers. */
    {
        WLAN_CONNECTION_PARAMETERS Params;
        LONG before = ConnComplete;
        ZeroMemory(&Params, sizeof(Params));
        Params.wlanConnectionMode = wlan_connection_mode_profile;
        Params.strProfile = L"HiddenNet";
        Params.dot11BssType = dot11_BSS_type_infrastructure;
        Error = WlanConnect(Client, Interface, &Params, NULL);
        ok(Error == ERROR_SUCCESS, "WlanConnect by the hidden profile failed: %lu\n", Error);
        ok(WaitConnected(Client, Interface, 5000), "Not connected to the hidden network within 5s (state %lu)\n",
           QueryState(Client, Interface));
        ok(ConnComplete > before, "No connection-complete notification for the hidden network\n");
        Error = QueryConnection(Client, Interface, &Attr);
        if (Attr != NULL)
        {
            ok(Attr->wlanAssociationAttributes.dot11Ssid.uSSIDLength == Ssid.uSSIDLength &&
               memcmp(Attr->wlanAssociationAttributes.dot11Ssid.ucSSID, Ssid.ucSSID, Ssid.uSSIDLength) == 0,
               "Connected to SSID %.*s, expected %s\n",
               (int)Attr->wlanAssociationAttributes.dot11Ssid.uSSIDLength,
               (const char*)Attr->wlanAssociationAttributes.dot11Ssid.ucSSID, VWIFI_HIDDEN_SSID);
            ok(memcmp(Attr->wlanAssociationAttributes.dot11Bssid, HiddenBssid, sizeof(HiddenBssid)) == 0,
               "Connected to another BSS than the hidden one\n");
            ok(lstrcmpW(Attr->strProfileName, L"HiddenNet") == 0, "Connected by profile %ls\n", Attr->strProfileName);
            WlanFreeMemory(Attr);
        }
        else
            ok(FALSE, "No current connection after connecting to the hidden network\n");
    }

    Error = WlanDisconnect(Client, Interface, NULL);
    ok(Error == ERROR_SUCCESS, "WlanDisconnect failed: %lu\n", Error);
    /* Disconnected, the current-connection query has nothing to return (ERROR_INVALID_STATE). */
    ok(QueryState(Client, Interface) != wlan_interface_state_connected,
       "Still connected after WlanDisconnect (state %lu)\n", QueryState(Client, Interface));

    Error = WlanDeleteProfile(Client, Interface, L"HiddenNet", NULL);
    ok(Error == ERROR_SUCCESS, "Forgetting the hidden profile failed: %lu\n", Error);

Off:
    /* The command's reply (checked by SetHiddenBss) is the proof it is off the air: the class driver
     * merges every scan into a persistent BSS cache (nwifi msm.c, NwifiAggregateBssList), so an AP
     * that disappears stays listed until it ages out, like a real one going out of range. */
    Error = SetHiddenBss(Client, Interface, FALSE);
    ok(Error == ERROR_SUCCESS, "Taking the hidden BSS off the air failed: %lu\n", Error);
}

/* Which network the interface is connected to: 0 none, 1 ReactOS-Open, 2 another one. */
static int ConnectedTo(HANDLE Client, const GUID *Interface)
{
    PWLAN_CONNECTION_ATTRIBUTES Attr;
    int Result = 0;
    if (QueryConnection(Client, Interface, &Attr) == wlan_interface_state_connected && Attr != NULL)
        Result = lstrcmpW(Attr->strProfileName, L"ReactOS-Open") == 0 ? 1 : 2;
    if (Attr != NULL)
        WlanFreeMemory(Attr);
    return Result;
}

static void TestNoReconnectAfterManualDisconnect(HANDLE Client, const GUID *Interface)
{
    DWORD Error;
    DWORD Reason = 0;
    DWORD start;
    int seen;

    Error = WlanSetProfile(Client, Interface, 0, OpenAutoXml, NULL, TRUE, NULL, &Reason);
    ok(Error == ERROR_SUCCESS, "Setting the Open profile failed: %lu\n", Error);
    if (Error != ERROR_SUCCESS)
        return;
    Error = WlanSetProfile(Client, Interface, 0, RoamAutoXml, NULL, TRUE, NULL, &Reason);
    ok(Error == ERROR_SUCCESS, "Setting the Roam profile failed: %lu\n", Error);
    if (Error != ERROR_SUCCESS)
    {
        WlanDeleteProfile(Client, Interface, L"ReactOS-Open", NULL);
        return;
    }

    /* Auto-connect takes the strongest network, ReactOS-Open (-40 dBm). */
    Error = ScanAndWait(Client, Interface, NULL);
    start = GetTickCount();
    while (ConnectedTo(Client, Interface) == 0 && GetTickCount() - start < 20000)
        Sleep(250);
    ok(ConnectedTo(Client, Interface) == 1, "No automatic connection to ReactOS-Open within 20s\n");
    if (ConnectedTo(Client, Interface) != 1)
        goto Cleanup;

    /* The user disconnects it: the service scans at once, and with the strongest network
     * skipped the other profile's network is taken.  ReactOS-Open must not come back. */
    Error = WlanDisconnect(Client, Interface, NULL);
    ok(Error == ERROR_SUCCESS, "WlanDisconnect failed: %lu\n", Error);
    seen = 0;
    start = GetTickCount();
    while (GetTickCount() - start < 15000)
    {
        int now = ConnectedTo(Client, Interface);
        if (now == 1)
            break;
        if (now == 2 && seen == 0)
            seen = 2;
        Sleep(250);
    }
    ok(seen == 2, "No automatic connection to the other network within 15s after the disconnect\n");
    ok(ConnectedTo(Client, Interface) != 1,
       "ReactOS-Open, the network the user disconnected, was reconnected although it is the strongest\n");

    /* A connect by the user releases the skip. */
    {
        WLAN_CONNECTION_PARAMETERS Params;
        ZeroMemory(&Params, sizeof(Params));
        Params.wlanConnectionMode = wlan_connection_mode_profile;
        Params.strProfile = L"ReactOS-Open";
        Params.dot11BssType = dot11_BSS_type_infrastructure;
        Error = WlanConnect(Client, Interface, &Params, NULL);
        ok(Error == ERROR_SUCCESS, "WlanConnect to ReactOS-Open failed: %lu\n", Error);
        start = GetTickCount();
        while (ConnectedTo(Client, Interface) != 1 && GetTickCount() - start < 5000)
            Sleep(250);
        ok(ConnectedTo(Client, Interface) == 1, "Not connected to ReactOS-Open 5s after the user asked for it\n");
    }
    WlanDisconnect(Client, Interface, NULL);

Cleanup:
    WlanDeleteProfile(Client, Interface, L"ReactOS-Open", NULL);
    WlanDeleteProfile(Client, Interface, L"ReactOS-Roam", NULL);
}

static VOID RunTest(HANDLE Client, void (*Test)(HANDLE, const GUID *))
{
    SP_DEVINFO_DATA Device;
    HDEVINFO Devices = INVALID_HANDLE_VALUE;
    GUID Interface;
    DWORD Error;

    if (!InstallVwifi(&Devices, &Device))
    {
        skip("The vwifi adapter could not be installed\n");
        return;
    }
    if (WaitInterface(Client, Devices, &Device, &Interface))
    {
        Error = WlanRegisterNotification(Client, WLAN_NOTIFICATION_SOURCE_ACM,
                                         FALSE, NotificationCallback, NULL, NULL, NULL);
        ok(Error == ERROR_SUCCESS, "WlanRegisterNotification failed: %lu\n", Error);
        Test(Client, &Interface);
    }
    else
        skip("Wireless interface never appeared\n");
    RemoveVwifi(Devices, &Device);
}

START_TEST(WlanHiddenNetwork)
{
    DWORD NegotiatedVersion;
    HANDLE Client;
    DWORD Error = WlanOpenHandle(WLAN_API_VERSION_2_0, NULL, &NegotiatedVersion, &Client);
    if (Error == ERROR_SERVICE_NOT_ACTIVE)
    {
        skip("WlanSvc is not running\n");
        return;
    }
    ok(Error == ERROR_SUCCESS, "WlanOpenHandle failed: %lu\n", Error);
    if (Error == ERROR_SUCCESS)
    {
        RunTest(Client, TestHiddenNetwork);
        WlanCloseHandle(Client, NULL);
    }
}

START_TEST(WlanNoReconnectAfterManualDisconnect)
{
    DWORD NegotiatedVersion;
    HANDLE Client;
    DWORD Error = WlanOpenHandle(WLAN_API_VERSION_2_0, NULL, &NegotiatedVersion, &Client);
    if (Error == ERROR_SERVICE_NOT_ACTIVE)
    {
        skip("WlanSvc is not running\n");
        return;
    }
    ok(Error == ERROR_SUCCESS, "WlanOpenHandle failed: %lu\n", Error);
    if (Error == ERROR_SUCCESS)
    {
        RunTest(Client, TestNoReconnectAfterManualDisconnect);
        WlanCloseHandle(Client, NULL);
    }
}
