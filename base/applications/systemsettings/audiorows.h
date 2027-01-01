/*
 * PROJECT:     LiberNT Settings
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The apps of the Sound page with the devices assigned to them
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#pragma once

#include <cwctype>
#include <string>
#include <vector>

/* A session of a program on an endpoint, as the session enumerator of that endpoint lists it */
struct AudioAppSession
{
    std::wstring Program;
    std::wstring Name;
    std::wstring InstanceId;
    std::wstring DeviceId;
    float Level = 1.0f;
    bool Muted = false;
};

struct AudioAppDevice
{
    std::wstring Id;
    std::wstring Name;
    bool Active = true;
};

struct AudioRowStrings
{
    std::wstring Default;
    std::wstring Unavailable;
    std::wstring OutputFormat;
    std::wstring InputFormat;
    std::wstring UnavailableFormat;
    std::wstring Separator;
};

/* One program of the list; Sessions index the sessions the list was built from */
struct AudioAppRow
{
    std::wstring Program;
    std::wstring Name;
    std::vector<size_t> Sessions;
    float Level = 1.0f;
    bool Muted = false;
    std::wstring OutputId;
    std::wstring OutputName;
    bool OutputAvailable = true;
    std::vector<std::wstring> OutputOptions;
    std::vector<std::wstring> OutputIds;
    int OutputSelected = 0;
    std::wstring InputId;
    std::wstring InputName;
    bool InputAvailable = true;
    std::vector<std::wstring> InputOptions;
    std::vector<std::wstring> InputIds;
    int InputSelected = 0;
    bool Routed = false;
};

inline bool
AudioSamePath(const std::wstring &left, const std::wstring &right)
{
    if (left.size() != right.size())
        return false;
    for (size_t i = 0; i < left.size(); i++)
    {
        if (towlower(left[i]) != towlower(right[i]))
            return false;
    }
    return true;
}

/* The file name of a program path, without its extension */
inline std::wstring
AudioProgramName(const std::wstring &program)
{
    size_t start = program.find_last_of(L"\\/");
    std::wstring name = start == std::wstring::npos ? program : program.substr(start + 1);
    size_t dot = name.find_last_of(L'.');

    if (dot != std::wstring::npos && dot > 0)
        name.erase(dot);
    return name;
}

/* The text of a format with one %s */
inline std::wstring
AudioFormat(const std::wstring &format, const std::wstring &text)
{
    size_t at = format.find(L"%s");

    return at == std::wstring::npos ? format : format.substr(0, at) + text + format.substr(at + 2);
}

/* "Default", the active devices of the flow, and then an assignment that no active device answers to; the ids of the options in the same order */
inline void
AudioDeviceOptions(const std::vector<AudioAppDevice> &devices, const std::wstring &assigned, const AudioRowStrings &strings,
                   std::vector<std::wstring> &options, std::vector<std::wstring> &ids, int &selected, bool &available)
{
    options.clear();
    ids.clear();
    selected = 0;
    available = true;
    options.push_back(strings.Default);
    ids.push_back(std::wstring());
    for (const AudioAppDevice &device : devices)
    {
        if (!device.Active)
            continue;
        options.push_back(device.Name);
        ids.push_back(device.Id);
        if (device.Id == assigned)
            selected = (int)options.size() - 1;
    }
    if (assigned.empty())
        return;
    if (selected)
        return;
    for (const AudioAppDevice &device : devices)
    {
        if (device.Id != assigned || device.Active)
            continue;
        options.push_back(AudioFormat(strings.UnavailableFormat, device.Name));
        ids.push_back(device.Id);
        selected = (int)options.size() - 1;
        available = false;
        return;
    }
    options.push_back(strings.Unavailable);
    ids.push_back(assigned);
    selected = (int)options.size() - 1;
    available = false;
}

inline void
AudioAssignDevices(AudioAppRow &row, const std::vector<AudioAppDevice> &render, const std::vector<AudioAppDevice> &capture,
                   const std::vector<std::pair<std::wstring, std::wstring>> &assignedRender,
                   const std::vector<std::pair<std::wstring, std::wstring>> &assignedCapture, const AudioRowStrings &strings)
{
    for (const auto &assignment : assignedRender)
    {
        if (AudioSamePath(assignment.first, row.Program))
            row.OutputId = assignment.second;
    }
    for (const auto &assignment : assignedCapture)
    {
        if (AudioSamePath(assignment.first, row.Program))
            row.InputId = assignment.second;
    }
    AudioDeviceOptions(render, row.OutputId, strings, row.OutputOptions, row.OutputIds, row.OutputSelected, row.OutputAvailable);
    AudioDeviceOptions(capture, row.InputId, strings, row.InputOptions, row.InputIds, row.InputSelected, row.InputAvailable);
    for (const AudioAppDevice &device : render)
    {
        if (device.Id == row.OutputId)
            row.OutputName = device.Name;
    }
    for (const AudioAppDevice &device : capture)
    {
        if (device.Id == row.InputId)
            row.InputName = device.Name;
    }
    row.Routed = !row.OutputId.empty() || !row.InputId.empty();
}

/* Every program with a session on a device, once, then every program with an assignment and no session */
inline std::vector<AudioAppRow>
BuildAudioAppRows(const std::vector<AudioAppSession> &sessions, const std::vector<AudioAppDevice> &render,
                  const std::vector<AudioAppDevice> &capture,
                  const std::vector<std::pair<std::wstring, std::wstring>> &assignedRender,
                  const std::vector<std::pair<std::wstring, std::wstring>> &assignedCapture, const AudioRowStrings &strings)
{
    std::vector<AudioAppRow> rows;

    for (size_t i = 0; i < sessions.size(); i++)
    {
        const AudioAppSession &session = sessions[i];
        size_t at = rows.size();

        if (!session.Program.empty())
        {
            for (size_t r = 0; r < rows.size(); r++)
            {
                if (AudioSamePath(rows[r].Program, session.Program))
                {
                    at = r;
                    break;
                }
            }
        }
        if (at == rows.size())
        {
            AudioAppRow row;

            row.Program = session.Program;
            row.Name = session.Name;
            row.Level = session.Level;
            row.Muted = session.Muted;
            rows.push_back(row);
        }
        rows[at].Sessions.push_back(i);
    }
    for (int flow = 0; flow < 2; flow++)
    {
        const auto &assignments = flow ? assignedCapture : assignedRender;
        for (const auto &assignment : assignments)
        {
            if (assignment.first.empty())
                continue;
            bool listed = false;
            for (const AudioAppRow &row : rows)
            {
                if (AudioSamePath(row.Program, assignment.first))
                {
                    listed = true;
                    break;
                }
            }
            if (listed)
                continue;
            AudioAppRow row;

            row.Program = assignment.first;
            row.Name = AudioProgramName(assignment.first);
            rows.push_back(row);
        }
    }
    for (AudioAppRow &row : rows)
    {
        if (!row.Program.empty())
            AudioAssignDevices(row, render, capture, assignedRender, assignedCapture, strings);
        else
        {
            row.OutputOptions.push_back(strings.Default);
            row.OutputIds.push_back(std::wstring());
            row.InputOptions.push_back(strings.Default);
            row.InputIds.push_back(std::wstring());
        }
    }
    return rows;
}

/* The name of an assigned device for a caption: its own, marked when it cannot be used, or the name of no device */
inline std::wstring
AudioDeviceCaption(const std::wstring &name, bool available, const AudioRowStrings &strings)
{
    if (name.empty())
        return strings.Unavailable;
    return available ? name : AudioFormat(strings.UnavailableFormat, name);
}

/* The caption of a row: the devices assigned to the program, marked when one of them cannot be used */
inline std::wstring
AudioRowDetail(const AudioAppRow &row, const AudioRowStrings &strings)
{
    std::wstring detail;
    std::vector<std::wstring> parts;

    if (!row.OutputId.empty())
        parts.push_back(AudioFormat(strings.OutputFormat, AudioDeviceCaption(row.OutputName, row.OutputAvailable, strings)));
    if (!row.InputId.empty())
        parts.push_back(AudioFormat(strings.InputFormat, AudioDeviceCaption(row.InputName, row.InputAvailable, strings)));
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (i)
            detail += strings.Separator;
        detail += parts[i];
    }
    return detail;
}
