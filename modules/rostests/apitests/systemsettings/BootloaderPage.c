/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test the switches of the Bootloader page against the boot store
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include <apitest.h>
#include <windows.h>
#include <ntstatus.h>
#include <ndk/ketypes.h>

#define ROW_PREFIX     "SETROWS: "
#define STARTUP_CHOICE ROW_PREFIX "Startup | Choice | Default system |"
#define TEST_SIGNING   ROW_PREFIX "Startup | Toggle | Test signing | "
#define SYSTEM_ROW     ROW_PREFIX "Systems in the boot menu | Navigate |"

typedef struct _PAGE_ROWS
{
    ULONG Rows;
    ULONG Systems;
    BOOL DefaultChoice;
    CHAR TestSigning[32];
    BOOL Done;
} PAGE_ROWS;

static VOID
CountRow(HANDLE Process, const OUTPUT_DEBUG_STRING_INFO *Info, PAGE_ROWS *Page)
{
    CHAR Text[512];
    SIZE_T Length = min((SIZE_T)Info->nDebugStringLength, sizeof(Text) - 1), Read = 0;

    /* The system hands debug strings over in the ANSI code page. */
    if (Info->fUnicode || !ReadProcessMemory(Process, Info->lpDebugStringData, Text, Length, &Read))
        return;
    Text[Read] = ANSI_NULL;
    if (strncmp(Text, ROW_PREFIX, sizeof(ROW_PREFIX) - 1))
        return;

    if (!strncmp(Text, ROW_PREFIX "DONE", sizeof(ROW_PREFIX "DONE") - 1))
        Page->Done = TRUE;
    else
        Page->Rows++;
    if (!strncmp(Text, SYSTEM_ROW, sizeof(SYSTEM_ROW) - 1))
        Page->Systems++;
    if (!strncmp(Text, STARTUP_CHOICE, sizeof(STARTUP_CHOICE) - 1))
        Page->DefaultChoice = TRUE;
    if (!strncmp(Text, TEST_SIGNING, sizeof(TEST_SIGNING) - 1))
    {
        lstrcpynA(Page->TestSigning, Text + sizeof(TEST_SIGNING) - 1, sizeof(Page->TestSigning));
        Page->TestSigning[strcspn(Page->TestSigning, "\r\n")] = ANSI_NULL;
    }
}

static VOID
ReadPage(const PROCESS_INFORMATION *Info, PAGE_ROWS *Page)
{
    DEBUG_EVENT Event;
    DWORD Status;

    do
    {
        if (!WaitForDebugEvent(&Event, INFINITE))
            return;

        Status = DBG_CONTINUE;
        if (Event.dwDebugEventCode == OUTPUT_DEBUG_STRING_EVENT)
            CountRow(Info->hProcess, &Event.u.DebugString, Page);
        else if (Event.dwDebugEventCode == EXCEPTION_DEBUG_EVENT &&
                 Event.u.Exception.ExceptionRecord.ExceptionCode != EXCEPTION_BREAKPOINT)
            Status = DBG_EXCEPTION_NOT_HANDLED;
        ContinueDebugEvent(Event.dwProcessId, Event.dwThreadId, Status);
    } while (Event.dwDebugEventCode != EXIT_PROCESS_DEBUG_EVENT);
}

static BOOL
RunSettings(PCWSTR Arguments, PAGE_ROWS *Page)
{
    WCHAR Path[MAX_PATH], Command[MAX_PATH + 128];
    STARTUPINFOW Startup = { sizeof(Startup) };
    PROCESS_INFORMATION Info;

    ZeroMemory(Page, sizeof(*Page));
    GetWindowsDirectoryW(Path, ARRAYSIZE(Path));
    lstrcatW(Path, L"\\ImmersiveControlPanel\\systemsettings.exe");
    wsprintfW(Command, L"\"%s\" /selftest %s", Path, Arguments);
    if (!CreateProcessW(Path, Command, NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &Startup, &Info))
    {
        skip("systemsettings.exe did not start, error %lu\n", GetLastError());
        return FALSE;
    }
    ReadPage(&Info, Page);
    CloseHandle(Info.hThread);
    CloseHandle(Info.hProcess);
    return TRUE;
}

static DWORD
RunBcdedit(PCWSTR Arguments, PSTR Output, DWORD Size)
{
    WCHAR Path[MAX_PATH], Command[MAX_PATH + 128];
    SECURITY_ATTRIBUTES Inherit = { sizeof(Inherit), NULL, TRUE };
    STARTUPINFOW Startup = { sizeof(Startup) };
    PROCESS_INFORMATION Info;
    HANDLE Read, Write;
    CHAR Rest[256];
    DWORD Length = 0, Bytes, Code = MAXDWORD;

    Output[0] = ANSI_NULL;
    GetSystemDirectoryW(Path, ARRAYSIZE(Path));
    lstrcatW(Path, L"\\bcdedit.exe");
    wsprintfW(Command, L"\"%s\" %s", Path, Arguments);
    if (!CreatePipe(&Read, &Write, &Inherit, 0))
        return MAXDWORD;
    SetHandleInformation(Read, HANDLE_FLAG_INHERIT, 0);
    Startup.dwFlags = STARTF_USESTDHANDLES;
    Startup.hStdOutput = Write;
    Startup.hStdError = Write;
    if (!CreateProcessW(Path, Command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &Startup, &Info))
    {
        CloseHandle(Write);
        CloseHandle(Read);
        return MAXDWORD;
    }
    CloseHandle(Write);
    while (Length < Size - 1 && ReadFile(Read, Output + Length, Size - 1 - Length, &Bytes, NULL) && Bytes)
        Length += Bytes;
    while (ReadFile(Read, Rest, sizeof(Rest), &Bytes, NULL) && Bytes);
    Output[Length] = ANSI_NULL;
    WaitForSingleObject(Info.hProcess, INFINITE);
    GetExitCodeProcess(Info.hProcess, &Code);
    CloseHandle(Info.hThread);
    CloseHandle(Info.hProcess);
    CloseHandle(Read);
    return Code;
}

/* What bcdedit lists for the default system: "Yes", "No", or "" when the entry has no such value */
static BOOL
StoredTestSigning(PSTR Value, DWORD Size)
{
    CHAR Output[8192];
    PSTR Line;
    DWORD Code;

    Value[0] = ANSI_NULL;
    Code = RunBcdedit(L"/enum {default}", Output, sizeof(Output));
    ok(Code == 0, "bcdedit /enum {default} returned %lu\n", Code);
    if (Code != 0)
        return FALSE;
    Line = strstr(Output, "testsigning");
    if (!Line)
        return TRUE;
    Line += sizeof("testsigning") - 1;
    Line += strspn(Line, " ");
    lstrcpynA(Value, Line, min(Size, strcspn(Line, "\r\n") + 1));
    return TRUE;
}

static VOID
RestoreTestSigning(PCSTR Initial)
{
    CHAR Value[16], Output[1024];
    DWORD Code;

    if (StoredTestSigning(Value, sizeof(Value)) && !strcmp(Value, Initial))
        return;
    Code = RunBcdedit(!Initial[0] ? L"/deletevalue {default} testsigning" :
                      !strcmp(Initial, "Yes") ? L"/set {default} testsigning on" : L"/set {default} testsigning off",
                      Output, sizeof(Output));
    ok(Code == 0, "restoring \"%s\" returned %lu: %s\n", Initial, Code, Output);
    ok(StoredTestSigning(Value, sizeof(Value)) && !strcmp(Value, Initial), "the store keeps \"%s\", not \"%s\"\n", Value, Initial);
}

static VOID
TestTestSigning(VOID)
{
    static const struct { PCWSTR Command; PCSTR Row; } Stored[] =
    {
        { L"/set {default} testsigning on", "on" },
        { L"/set {default} testsigning off", "off" },
        { L"/set {default} testsigning on", "on" },
        { L"/deletevalue {default} testsigning", "off" },
    };
    static const struct { PCWSTR Arguments; PCSTR Row; PCSTR Value; } Switched[] =
    {
        { L"settings-choose bootloader \"Test signing\" on", "on", "Yes" },
        { L"settings-choose bootloader \"Test signing\" off", "off", "No" },
    };
    CHAR Initial[16], Value[16], Output[1024];
    PAGE_ROWS Page;
    DWORD Code;
    ULONG i;

    if (!StoredTestSigning(Initial, sizeof(Initial)))
    {
        skip("the value to restore is unknown\n");
        return;
    }
    Code = RunBcdedit(L"/set {default} testsigning off", Output, sizeof(Output));
    ok(Code == 0, "bcdedit returned %lu: %s\n", Code, Output);
    for (i = 0; i < ARRAYSIZE(Stored); i++)
    {
        Code = RunBcdedit(Stored[i].Command, Output, sizeof(Output));
        ok(Code == 0, "%ls returned %lu: %s\n", Stored[i].Command, Code, Output);
        if (!RunSettings(L"settings-rows bootloader", &Page))
            break;
        ok(!strcmp(Page.TestSigning, Stored[i].Row), "after %ls the switch is \"%s\", not \"%s\"\n",
           Stored[i].Command, Page.TestSigning, Stored[i].Row);
    }
    for (i = 0; i < ARRAYSIZE(Switched); i++)
    {
        if (!RunSettings(Switched[i].Arguments, &Page))
            break;
        StoredTestSigning(Value, sizeof(Value));
        ok(!strcmp(Value, Switched[i].Value), "after %ls bcdedit lists \"%s\", not \"%s\"\n",
           Switched[i].Arguments, Value, Switched[i].Value);
        if (!RunSettings(L"settings-rows bootloader", &Page))
            break;
        ok(!strcmp(Page.TestSigning, Switched[i].Row), "after %ls the switch is \"%s\", not \"%s\"\n",
           Switched[i].Arguments, Page.TestSigning, Switched[i].Row);
    }
    RestoreTestSigning(Initial);
}

/* The kernel ignores the value under Secure Boot: the switch offers only the way back */
static VOID
TestSecureBoot(VOID)
{
    CHAR Initial[16], Output[1024];
    PAGE_ROWS Page;
    DWORD Code;

    if (!StoredTestSigning(Initial, sizeof(Initial)))
    {
        skip("the value to restore is unknown\n");
        return;
    }
    Code = RunBcdedit(L"/set {default} testsigning on", Output, sizeof(Output));
    ok(Code == 0, "bcdedit returned %lu: %s\n", Code, Output);
    if (RunSettings(L"settings-rows bootloader", &Page))
        ok(!strcmp(Page.TestSigning, "on"), "a value that is on shows \"%s\"\n", Page.TestSigning);
    Code = RunBcdedit(L"/set {default} testsigning off", Output, sizeof(Output));
    ok(Code == 0, "bcdedit returned %lu: %s\n", Code, Output);
    if (RunSettings(L"settings-rows bootloader", &Page))
        ok(!strcmp(Page.TestSigning, "off (disabled)"), "a value that is off shows \"%s\"\n", Page.TestSigning);
    RestoreTestSigning(Initial);
}

START_TEST(BootloaderPage)
{
    PAGE_ROWS Page;

    if (!RunSettings(L"settings-rows bootloader", &Page))
        return;
    if (!Page.Systems)
    {
        skip("the page lists no system (%lu rows) or is in another language\n", Page.Rows);
        return;
    }
    ok(Page.Done, "the page was cut short after %lu rows\n", Page.Rows);
    ok(!Page.DefaultChoice, "the page has its own list for the default system\n");

    if (SharedUserData->DbgSecureBootEnabled)
        TestSecureBoot();
    else
        TestTestSigning();
}
