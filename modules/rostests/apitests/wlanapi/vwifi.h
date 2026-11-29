/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Installs and removes the vwifi test adapter
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 */

#pragma once

#include <wlanapi.h>

BOOL InstallVwifi(HDEVINFO *Devices, SP_DEVINFO_DATA *Device);
VOID RemoveVwifi(HDEVINFO Devices, SP_DEVINFO_DATA *Device);
BOOL WaitInterface(HANDLE Client, HDEVINFO Devices, SP_DEVINFO_DATA *Device, GUID *Interface);

/* The fixture's hidden BSS: a WPA2-PSK access point whose beacons carry an empty SSID IE and
 * which answers only a probe request naming it (IEEE 802.11 7.3.2.1).  It is off the air until a
 * test puts it on, so the other tests' BSS counts do not change.  The switch is a vendor command
 * of the vwifi miniport: WlanIhvControl(wlan_ihv_control_type_driver) -> the service's
 * IOCTL_NWIFI_IHV_CONTROL -> nwifi's method request of OID_DOT11_NIC_SPECIFIC_EXTENSION
 * (windot11.h: OID_DOT11_NDIS_START + 92, the Native 802.11 OID that carries IHV-specific data
 * between the IHV and the miniport, which is what wlan_ihv_control_type_driver is defined to
 * reach).  Input { 'V', VWIFI_IHV_CMD_HIDDEN_BSS, 0/1 }, output { 'V', VWIFI_IHV_CMD_HIDDEN_BSS,
 * state }; any other input is echoed byte-reversed (WlanIhvControl's own test). */
#define VWIFI_HIDDEN_SSID           "HiddenNet"
#define VWIFI_HIDDEN_KEY            L"    cccccccc    "
#define VWIFI_IHV_MAGIC             0x56
#define VWIFI_IHV_CMD_HIDDEN_BSS    0x01

DWORD SetHiddenBss(HANDLE Client, const GUID *Interface, BOOL On);
