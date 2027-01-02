/*
 * PROJECT:     LiberNT test tools
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Record a first start of Visual Studio with a second, empty profile
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */
/*
 * vsfirst: first start of Visual Studio 2026 with a second, empty profile.
 * Records windows, threads, processes and their ends in C:\logs\vs-first-start. It only looks:
 * it stops no thread, reads no registers, writes no dump and doesn't touch the normal profile.
 * Usage: vsfirst [seconds without a window before the state is saved, default 150]
 */
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <stdarg.h>

typedef struct { LARGE_INTEGER Kernel, User, Created; ULONG WaitTime; PVOID Start; HANDLE Pid, Tid; LONG Priority, Base; ULONG Switches, State, Reason; } THREAD;
typedef struct { ULONG Next, Threads; LARGE_INTEGER Reserved[3], Created, User, Kernel; UNICODE_STRING Name; LONG Priority; HANDLE Pid, Parent; ULONG Handles; } PROCESS;
typedef struct { DWORD Pid; LONGLONG Created; HANDLE Handle; BOOL Seen, IsVs; WCHAR Name[64]; } KNOWN;

static FILE *Log;
static WCHAR OutDir[MAX_PATH];
static ULONG Start;
static KNOWN Known[512];
static int KnownCount, Visible, Large;
static HWND Page, Main;
static BOOL Passed;  /* the pages are gone */
static BOOL Crashed; /* the program for crash reports was started for Visual Studio */
static char Windows[16384], Before[16384];

static void Say(const char *Format, ...)
{
    va_list a; char b[4096];
    va_start(a, Format); _vsnprintf(b, sizeof(b) - 1, Format, a); b[sizeof(b) - 1] = 0; va_end(a);
    fprintf(Log, "%7.1f  %s\n", (GetTickCount() - Start) / 1000.0, b); fflush(Log);
}

static BYTE *Snapshot(void)
{
    ULONG l = 0x800000; BYTE *b = malloc(l);
    if (b && NtQuerySystemInformation(SystemProcessInformation, b, l, &l) >= 0) return b;
    free(b); return NULL;
}

static void CommandLine(HANDLE h, WCHAR *Text, ULONG Chars)
{
    BYTE b[8192]; ULONG l; UNICODE_STRING *s = (UNICODE_STRING *)b;
    Text[0] = 0;
    if (h && NtQueryInformationProcess(h, 60 /* ProcessCommandLineInformation */, b, sizeof(b), &l) >= 0 && s->Buffer)
        _snwprintf(Text, Chars - 1, L"%.*ls", s->Length / 2, s->Buffer);
    Text[Chars - 1] = 0;
}

static BOOL IsVsProcess(DWORD Pid)
{
    for (int i = 0; i < KnownCount; i++) if (Known[i].Pid == Pid && Known[i].Handle && Known[i].IsVs) return TRUE;
    return FALSE;
}

/* Every process that starts or ends. Returns how many devenv.exe run. */
static int Processes(BOOL First)
{
    BYTE *b = Snapshot(), *p = b; int vs = 0;
    if (!b) return -1;
    for (int i = 0; i < KnownCount; i++) Known[i].Seen = FALSE;
    for (;;)
    {
        PROCESS *s = (PROCESS *)p; DWORD pid = (DWORD)(ULONG_PTR)s->Pid; KNOWN *k = NULL;
        for (int i = 0; i < KnownCount; i++) if (Known[i].Pid == pid && Known[i].Created == s->Created.QuadPart) k = &Known[i];
        if (!k && pid && KnownCount < 512)
        {
            WCHAR c[2048];
            k = &Known[KnownCount++]; ZeroMemory(k, sizeof(*k)); k->Pid = pid; k->Created = s->Created.QuadPart;
            _snwprintf(k->Name, 63, L"%.*ls", s->Name.Length / 2, s->Name.Buffer ? s->Name.Buffer : L"");
            k->Handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
            k->IsVs = !_wcsicmp(k->Name, L"devenv.exe"); CommandLine(k->Handle, c, 2048);
            if (!First && !_wcsicmp(k->Name, L"werfault.exe"))
                for (int i = 0; i < KnownCount; i++)
                {
                    WCHAR a[32]; _snwprintf(a, 32, L" -p %lu ", Known[i].Pid);
                    if (Known[i].IsVs && wcsstr(c, a)) Crashed = TRUE;
                }
            Say("%s process %lu parent %lu %ls: %ls", First ? "runs " : "START", pid, (DWORD)(ULONG_PTR)s->Parent, k->Name, c);
        }
        if (k) { k->Seen = TRUE; vs += k->IsVs; }
        if (!s->Next) break;
        p += s->Next;
    }
    free(b);
    for (int i = 0; i < KnownCount; i++)
        if (!Known[i].Seen)
        {
            DWORD code = 0xffffffff; if (Known[i].Handle) { GetExitCodeProcess(Known[i].Handle, &code); CloseHandle(Known[i].Handle); }
            Say("END   process %lu %ls, exit code %lx", Known[i].Pid, Known[i].Name, code); Known[i--] = Known[--KnownCount];
        }
    return vs;
}

static void Threads(void)
{
    BYTE *b = Snapshot(), *p = b; int locks, alerts;
    if (!b) return;
    for (;;)
    {
        PROCESS *s = (PROCESS *)p; THREAD *t = (THREAD *)(p + 256); /* size of SYSTEM_PROCESS_INFORMATION on 64-bit */
        if (IsVsProcess((DWORD)(ULONG_PTR)s->Pid))
        {
            locks = alerts = 0;
            for (ULONG i = 0; i < s->Threads; i++) { locks += t[i].State == 5 && t[i].Reason == 21; alerts += t[i].State == 5 && t[i].Reason == 37; }
            Say("devenv %lu: threads %lu, waiting for a keyed event %d, for an alert %d, processor time %lld ms, handles %lu", (DWORD)(ULONG_PTR)s->Pid, s->Threads, locks, alerts,
                (s->User.QuadPart + s->Kernel.QuadPart) / 10000, s->Handles);
            for (ULONG i = 0; i < s->Threads; i++)
                Say("  thread %llx state %lu reason %lu waittime %lu switches %lu time %lld", (ULONG64)t[i].Tid, t[i].State, t[i].Reason, t[i].WaitTime, t[i].Switches,
                    (t[i].User.QuadPart + t[i].Kernel.QuadPart) / 10000);
        }
        if (!s->Next) break;
        p += s->Next;
    }
    free(b);
}

static BOOL CALLBACK Window(HWND w, LPARAM p)
{
    DWORD pid; WCHAR c[128] = L"", t[256] = L""; RECT r; char line[1024];
    GetWindowThreadProcessId(w, &pid);
    if (!IsWindowVisible(w) || !IsVsProcess(pid)) return TRUE;
    GetClassNameW(w, c, 128); GetWindowRect(w, &r); InternalGetWindowText(w, t, 256);
    if (r.right - r.left > 50 && r.bottom - r.top > 50) Visible++;
    if (r.right - r.left > 700 && r.bottom - r.top > 450) { Large++; if (!Passed) Page = w; else if (w != Page) Main = w; }
    _snprintf(line, sizeof(line) - 1, "\n         window %p class %ls title \"%ls\" at %ld,%ld size %ldx%ld%s%s", w, c, t, r.left, r.top, r.right - r.left, r.bottom - r.top,
              IsIconic(w) ? " minimized" : "", IsHungAppWindow(w) ? " DOES NOT ANSWER" : "");
    line[sizeof(line) - 1] = 0;
    if (strlen(Windows) + strlen(line) < sizeof(Windows)) strcat(Windows, line);
    return TRUE;
}

static void EventLogs(void)
{
    static const WCHAR *Logs[] = { L"System32\\winevt\\Logs", L"System32\\config" }, *Kind[] = { L"*.evtx", L"*.evt" };
    WCHAR from[MAX_PATH], to[MAX_PATH], dir[MAX_PATH]; WIN32_FIND_DATAW d; HANDLE f;
    GetWindowsDirectoryW(dir, MAX_PATH);
    for (int i = 0; i < 2; i++)
    {
        _snwprintf(from, MAX_PATH, L"%ls\\%ls\\%ls", dir, Logs[i], Kind[i]);
        f = FindFirstFileW(from, &d);
        if (f == INVALID_HANDLE_VALUE) continue;
        do
        {
            if (!_wcsnicmp(d.cFileName, L"Sec", 3)) continue;
            _snwprintf(from, MAX_PATH, L"%ls\\%ls\\%ls", dir, Logs[i], d.cFileName); _snwprintf(to, MAX_PATH, L"%ls\\%ls", OutDir, d.cFileName);
            if (CopyFileW(from, to, FALSE)) Say("event log %ls copied", d.cFileName); else Say("event log %ls NOT copied, error %lu", d.cFileName, GetLastError());
        } while (FindNextFileW(f, &d));
        FindClose(f);
    }
}

/* One first start. TRUE: the window came. */
static BOOL Try(ULONG Limit)
{
    static const WCHAR ide[] = L"C:\\Program Files\\Microsoft Visual Studio\\18\\Community\\Common7\\IDE";
    WCHAR cmd[1024], path[MAX_PATH]; STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi; SYSTEMTIME t; SYSTEM_INFO s;
    ULONG gone = 0, came = 0, none = 0, last = 0, passedAt = 0; BOOL saved = FALSE, result = FALSE; int vs;

    GetLocalTime(&t); GetSystemInfo(&s); Start = GetTickCount(); KnownCount = 0; Page = Main = NULL; Passed = Crashed = FALSE; Before[0] = 0;
    CreateDirectoryW(L"C:\\logs", NULL); CreateDirectoryW(L"C:\\logs\\vs-first-start", NULL);
    _snwprintf(OutDir, MAX_PATH, L"C:\\logs\\vs-first-start\\%02u%02u%02u", t.wHour, t.wMinute, t.wSecond); CreateDirectoryW(OutDir, NULL);
    _snwprintf(path, MAX_PATH, L"%ls\\log.txt", OutDir); Log = _wfopen(path, L"w");
    if (!Log) { printf("\n   Cannot write to C:\\logs\\vs-first-start.\n"); return FALSE; }
    Say("%04u-%02u-%02u %02u:%02u, %lu processors, %d monitors, main screen %dx%d, all screens %dx%d at %d,%d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, s.dwNumberOfProcessors,
        GetSystemMetrics(SM_CMONITORS), GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN),
        GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN));
    Processes(TRUE);
    _snwprintf(cmd, 1024, L"\"%ls\\devenv.exe\" /rootsuffix First%02u%02u%02u /log \"%ls\\ActivityLog.xml\"", ide, t.wHour, t.wMinute, t.wSecond, OutDir);
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, ide, &si, &pi)) { Say("devenv did not start: error %lu", GetLastError()); printf("\n   Visual Studio did not start.\n"); fclose(Log); return FALSE; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    printf("\n\n   Visual Studio starts now as if for the first time,\n   with a second, empty profile. Your own profile is not touched.\n\n"
           "   1. Click through its pages as you did the first time: skip the sign-in,\n      pick the theme, click \"Start Visual Studio\".\n"
           "   2. Then wait and do nothing. Please do not start Visual Studio by hand.\n      This window tells you when it is done (after about %lu minutes at most).\n\n", Limit / 60000 + 2);

    for (;;)
    {
        ULONG now = GetTickCount();
        vs = Processes(FALSE); Visible = Large = 0; Main = NULL; Windows[0] = 0; EnumWindows(Window, 0);
        if (strcmp(Windows, Before)) { Say("windows now:%s", Windows[0] ? Windows : " none"); strcpy(Before, Windows); }
        if (Visible) gone = 0; else if (!gone) gone = now;
        if (Page && !Passed && !Visible && now - gone >= 3000) { Passed = TRUE; passedAt = gone; Say("THE PAGES ARE GONE"); }
        if (now - last >= (Passed && !Main ? 3000 : 15000)) { last = now; Threads(); }

        if (Crashed)
        {
            Say("VISUAL STUDIO CRASHED"); Sleep(3000); Processes(FALSE);
            printf("   Visual Studio crashed. This is recorded now.\n"
                   "   A box asks about saving a crash dump: please answer \"No\".\n"); break;
        }
        if (!Main) came = 0; else if (!came) came = now;
        if (Main && now - came >= 5000)
        {
            Say("THE WINDOW CAME %lu s after the pages", (came - passedAt) / 1000); result = TRUE;
            printf("   The window of Visual Studio came by itself after %lu seconds.\n", (came - passedAt) / 1000); break;
        }
        if (vs == 0) { if (!none) none = now; } else none = 0;
        if (none && now - none > 60000)
        {
            Say("devenv ENDED and was not started again for 60 s");
            printf("   Visual Studio ended by itself and did not start again.\n"); break;
        }
        if (Passed && !saved && now - passedAt > Limit)
        {
            saved = TRUE; Say("NO WINDOW for %lu s", (now - passedAt) / 1000); Threads(); EventLogs();
            printf("   No window for %lu seconds. The state is saved.\n   I keep watching for 2 more minutes...\n", (now - passedAt) / 1000);
        }
        if (saved && now - passedAt > Limit + 120000) { Say("still no window"); printf("   Still no window.\n"); break; }
        if (now - Start > 2400000) { Say("40 minutes are over"); break; }
        Sleep(1000);
    }
    Threads(); EventLogs(); Say("DONE"); fclose(Log);
    return result;
}

int main(int argc, char **argv)
{
    ULONG limit = (argc > 1 ? atoi(argv[1]) : 150) * 1000; char answer[16];
    setvbuf(stdout, NULL, _IONBF, 0);
    for (;;)
    {
        if (!Try(limit)) break;
        printf("\n   Please close Visual Studio. Then type y and press Enter to try once more with\n   another empty profile, or only press Enter to finish: ");
        if (!fgets(answer, sizeof(answer), stdin) || (answer[0] != 'y' && answer[0] != 'Y')) break;
    }
    printf("\n   Done. Please send the folder C:\\logs\\vs-first-start.\n   Press Enter to close this window.\n"); fgets(answer, sizeof(answer), stdin);
    return 0;
}
