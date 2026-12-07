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
extern void func_deviceformat(void);
extern void func_deviceremoval(void);
extern void func_deviceformat(void);
extern void func_devicetopology(void);
extern void func_endpointdriver(void);
extern void func_endpointvolume(void);
extern void func_exclusivestream(void);
extern void func_notifylock(void);
extern void func_oemformat(void);
extern void func_renderendpoint(void);
extern void func_renderstream(void);
extern void func_micprivacy(void);
extern void func_sandboxaudio(void);
extern void func_sandboxvolume(void);
extern void func_sessionapi(void);
extern void func_sessioncrossproc(void);
extern void func_sessionregistry(void);
extern void func_sessionpublic(void);
extern void func_sharedtiming(void);
extern void func_limiter(void);
extern void func_softwarevolume(void);
extern void func_volumenotify(void);
extern void func_wdmaudbroker(void);
extern void func_waveformat(void);

const struct test winetest_testlist[] =
{
    { "capturestream", func_capturestream },
    { "defaultdevice", func_defaultdevice },
    { "deviceenum", func_deviceenum },
    { "deviceformat", func_deviceformat },
    { "deviceremoval", func_deviceremoval },
    { "deviceformat", func_deviceformat },
    { "devicetopology", func_devicetopology },
    { "endpointdriver", func_endpointdriver },
    { "endpointvolume", func_endpointvolume },
    { "exclusivestream", func_exclusivestream },
    { "notifylock", func_notifylock },
    { "oemformat", func_oemformat },
    { "renderendpoint", func_renderendpoint },
    { "renderstream", func_renderstream },
    { "micprivacy", func_micprivacy },
    { "sandboxaudio", func_sandboxaudio },
    { "sandboxvolume", func_sandboxvolume },
    { "sessionapi", func_sessionapi },
    { "sessioncrossproc", func_sessioncrossproc },
    { "sessionregistry", func_sessionregistry },
    { "sessionpublic", func_sessionpublic },
    { "sharedtiming", func_sharedtiming },
    { "limiter", func_limiter },
    { "softwarevolume", func_softwarevolume },
    { "volumenotify", func_volumenotify },
    { "wdmaudbroker", func_wdmaudbroker },
    { "waveformat", func_waveformat },
    { 0, 0 }
};
