/*
 * PROJECT:     LiberNT API tests
 * COPYRIGHT:   Copyright 2026 Ahmed ARIF <arif.ing@outlook.com>
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Core Audio session registry API-test registration
 */

#define STANDALONE
#include <apitest.h>

extern void func_capturestream(void);
extern void func_defaultdevice(void);
extern void func_deviceenum(void);
extern void func_deviceremoval(void);
extern void func_deviceformat(void);
extern void func_devicetopology(void);
extern void func_endpointdriver(void);
extern void func_endpointvolume(void);
extern void func_exclusivestream(void);
extern void func_micprivacy(void);
extern void func_notifylock(void);
extern void func_renderendpoint(void);
extern void func_renderstream(void);
extern void func_sandboxaudio(void);
extern void func_sessionapi(void);
extern void func_sessioncrossproc(void);
extern void func_sessionregistry(void);
extern void func_sessionpublic(void);
extern void func_sharedtiming(void);
extern void func_wdmaudbroker(void);
extern void func_waveformat(void);

const struct test winetest_testlist[] =
{
    { "capturestream", func_capturestream },
    { "defaultdevice", func_defaultdevice },
    { "deviceenum", func_deviceenum },
    { "deviceremoval", func_deviceremoval },
    { "deviceformat", func_deviceformat },
    { "devicetopology", func_devicetopology },
    { "endpointdriver", func_endpointdriver },
    { "endpointvolume", func_endpointvolume },
    { "exclusivestream", func_exclusivestream },
    { "micprivacy", func_micprivacy },
    { "notifylock", func_notifylock },
    { "renderendpoint", func_renderendpoint },
    { "renderstream", func_renderstream },
    { "sandboxaudio", func_sandboxaudio },
    { "sessionapi", func_sessionapi },
    { "sessioncrossproc", func_sessioncrossproc },
    { "sessionregistry", func_sessionregistry },
    { "sessionpublic", func_sessionpublic },
    { "sharedtiming", func_sharedtiming },
    { "wdmaudbroker", func_wdmaudbroker },
    { "waveformat", func_waveformat },
    { 0, 0 }
};
