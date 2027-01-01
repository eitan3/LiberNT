/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The app list of the Sound page shows every program once, with the devices assigned to it
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include <initializer_list>
#include <string>
#include <vector>
#include <hostcheck.h>
#include "base/applications/systemsettings/audiorows.h"

static const AudioRowStrings Strings = { L"Default", L"Unavailable device", L"Output: %s", L"Input: %s", L"%s (unavailable)",
                                         L" \u00b7 " };

static bool
Same(const std::vector<std::wstring> &options, std::initializer_list<const wchar_t *> expected)
{
    if (options.size() != expected.size())
        return false;
    size_t i = 0;
    for (const wchar_t *text : expected)
    {
        if (options[i++] != text)
            return false;
    }
    return true;
}

static std::vector<AudioAppRow>
Build(const std::vector<AudioAppSession> &sessions, const std::vector<std::pair<std::wstring, std::wstring>> &render,
      const std::vector<std::pair<std::wstring, std::wstring>> &capture)
{
    std::vector<AudioAppDevice> devices[2] = {
        { { L"{0.0.0.00000000}.{a}", L"Speakers", true }, { L"{0.0.0.00000000}.{b}", L"Headphones", true },
          { L"{0.0.0.00000000}.{c}", L"HDMI", false } },
        { { L"{0.0.1.00000000}.{d}", L"Microphone", true }, { L"{0.0.1.00000000}.{e}", L"USB Mic", false } }
    };

    return BuildAudioAppRows(sessions, devices[0], devices[1], render, capture, Strings);
}

static void
CheckOneProgram()
{
    std::vector<AudioAppSession> sessions = {
        { L"c:\\apps\\player.exe", L"player", L"id1", L"{0.0.0.00000000}.{a}", 0.5f, false },
        { L"C:\\Apps\\Player.exe", L"player", L"id2", L"{0.0.0.00000000}.{b}", 0.25f, true },
    };
    std::vector<AudioAppRow> rows = Build(sessions, {}, {});

    HOST_CHECK(rows.size() == 1);
    HOST_CHECK(rows[0].Program == L"c:\\apps\\player.exe");
    HOST_CHECK(rows[0].Sessions.size() == 2 && rows[0].Sessions[0] == 0 && rows[0].Sessions[1] == 1);
    HOST_CHECK(rows[0].Level == 0.5f && !rows[0].Muted);
    HOST_CHECK(Same(rows[0].OutputOptions, { L"Default", L"Speakers", L"Headphones" }) && rows[0].OutputSelected == 0);
    HOST_CHECK(Same(rows[0].InputOptions, { L"Default", L"Microphone" }) && rows[0].InputSelected == 0);
    HOST_CHECK(!rows[0].Routed && rows[0].OutputAvailable && rows[0].InputAvailable);
    HOST_CHECK(AudioRowDetail(rows[0], Strings).empty());
}

static void
CheckAssignments()
{
    std::vector<AudioAppSession> sessions = { { L"c:\\apps\\player.exe", L"player", L"id1", L"{0.0.0.00000000}.{a}" } };

    std::vector<AudioAppRow> rows = Build(sessions, { { L"c:\\APPS\\PLAYER.EXE", L"{0.0.0.00000000}.{b}" } }, {});
    HOST_CHECK(rows.size() == 1 && rows[0].Routed && rows[0].OutputId == L"{0.0.0.00000000}.{b}");
    HOST_CHECK(rows[0].OutputAvailable && rows[0].OutputName == L"Headphones" && rows[0].OutputSelected == 2);
    HOST_CHECK(Same(rows[0].OutputOptions, { L"Default", L"Speakers", L"Headphones" }));
    HOST_CHECK(Same(rows[0].OutputIds, { L"", L"{0.0.0.00000000}.{a}", L"{0.0.0.00000000}.{b}" }));
    HOST_CHECK(AudioRowDetail(rows[0], Strings) == L"Output: Headphones");

    rows = Build(sessions, { { L"c:\\apps\\player.exe", L"{0.0.0.00000000}.{c}" } }, {});
    HOST_CHECK(rows.size() == 1 && !rows[0].OutputAvailable && rows[0].OutputName == L"HDMI");
    HOST_CHECK(Same(rows[0].OutputOptions, { L"Default", L"Speakers", L"Headphones", L"HDMI (unavailable)" }));
    HOST_CHECK(rows[0].OutputSelected == 3 && rows[0].OutputIds.back() == L"{0.0.0.00000000}.{c}");
    HOST_CHECK(AudioRowDetail(rows[0], Strings) == L"Output: HDMI (unavailable)");

    rows = Build(sessions, { { L"c:\\apps\\player.exe", L"{0.0.0.00000000}.{zz}" } }, {});
    HOST_CHECK(rows.size() == 1 && !rows[0].OutputAvailable && rows[0].OutputName.empty());
    HOST_CHECK(Same(rows[0].OutputOptions, { L"Default", L"Speakers", L"Headphones", L"Unavailable device" }));
    HOST_CHECK(rows[0].OutputSelected == 3 && rows[0].OutputIds.back() == L"{0.0.0.00000000}.{zz}");
    HOST_CHECK(AudioRowDetail(rows[0], Strings) == L"Output: Unavailable device");

    rows = Build(sessions, { { L"c:\\apps\\player.exe", L"{0.0.0.00000000}.{b}" } }, { { L"c:\\apps\\player.exe", L"{0.0.1.00000000}.{d}" } });
    HOST_CHECK(rows.size() == 1 && rows[0].Routed && rows[0].InputAvailable && rows[0].InputName == L"Microphone");
    HOST_CHECK(Same(rows[0].InputOptions, { L"Default", L"Microphone" }) && rows[0].InputSelected == 1);
    HOST_CHECK(AudioRowDetail(rows[0], Strings) == L"Output: Headphones \u00b7 Input: Microphone");

    rows = Build(sessions, {}, { { L"c:\\apps\\player.exe", L"{0.0.1.00000000}.{e}" } });
    HOST_CHECK(rows.size() == 1 && !rows[0].InputAvailable && rows[0].InputSelected == 2);
    HOST_CHECK(Same(rows[0].InputOptions, { L"Default", L"Microphone", L"USB Mic (unavailable)" }));
    HOST_CHECK(AudioRowDetail(rows[0], Strings) == L"Input: USB Mic (unavailable)");
}

static void
CheckWithoutSession()
{
    std::vector<AudioAppSession> sessions = { { L"", L"System sounds", L"id0", L"{0.0.0.00000000}.{a}" } };
    std::vector<AudioAppRow> rows = Build(sessions, { { L"c:\\gone\\old.exe", L"{0.0.0.00000000}.{b}" } }, {});

    HOST_CHECK(rows.size() == 2);
    HOST_CHECK(rows[0].Program.empty() && rows[0].Name == L"System sounds");
    HOST_CHECK(Same(rows[0].OutputOptions, { L"Default" }) && Same(rows[0].InputOptions, { L"Default" }) && !rows[0].Routed);
    HOST_CHECK(rows[1].Program == L"c:\\gone\\old.exe" && rows[1].Name == L"old" && rows[1].Sessions.empty());
    HOST_CHECK(rows[1].Routed && rows[1].OutputSelected == 2 && AudioRowDetail(rows[1], Strings) == L"Output: Headphones");

    rows = Build({}, { { L"c:\\gone\\old.exe", L"{0.0.0.00000000}.{b}" } }, { { L"C:\\Gone\\Old.exe", L"{0.0.1.00000000}.{d}" } });
    HOST_CHECK(rows.size() == 1 && rows[0].OutputSelected == 2 && rows[0].InputSelected == 1);
}

static void
CheckHelpers()
{
    std::vector<AudioAppDevice> devices[2] = {
        { { L"{0.0.0.00000000}.{a}", L"Speakers", true }, { L"{0.0.0.00000000}.{c}", L"HDMI", false } },
        { { L"{0.0.1.00000000}.{d}", L"Microphone", true }, { L"{0.0.1.00000000}.{e}", L"USB Mic", false } }
    };
    std::vector<std::wstring> options, ids;
    int selected;
    bool available;

    AudioDeviceOptions(devices[0], L"", Strings, options, ids, selected, available);
    HOST_CHECK(Same(options, { L"Default", L"Speakers" }) && Same(ids, { L"", L"{0.0.0.00000000}.{a}" }) && selected == 0 && available);
    AudioDeviceOptions(devices[1], L"{0.0.1.00000000}.{e}", Strings, options, ids, selected, available);
    HOST_CHECK(Same(options, { L"Default", L"Microphone", L"USB Mic (unavailable)" }) && selected == 2 && !available);
    HOST_CHECK(Same(ids, { L"", L"{0.0.1.00000000}.{d}", L"{0.0.1.00000000}.{e}" }));
    AudioDeviceOptions(devices[1], L"{0.0.1.00000000}.{d}", Strings, options, ids, selected, available);
    HOST_CHECK(Same(options, { L"Default", L"Microphone" }) && selected == 1 && available);

    HOST_CHECK(AudioProgramName(L"C:\\x\\y\\App.exe") == L"App");
    HOST_CHECK(AudioProgramName(L"app") == L"app");
    HOST_CHECK(AudioProgramName(L"C:\\x\\.hidden") == L".hidden");
    HOST_CHECK(AudioProgramName(L"C:\\dir\\") == L"");
    HOST_CHECK(AudioFormat(L"no placeholder", L"x") == L"no placeholder");
    HOST_CHECK(AudioSamePath(L"a\\B", L"A\\b") && !AudioSamePath(L"a\\b", L"a\\b\\"));
}

int
main(void)
{
    CheckOneProgram();
    CheckAssignments();
    CheckWithoutSession();
    CheckHelpers();
    return HOST_CHECK_DONE();
}
