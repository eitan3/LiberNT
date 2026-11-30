/*
 * PROJECT:     LiberNT SMB client engine
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     smbc service: starts the redirector and answers its upcalls
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 *
 * A Win32 service on the nfsd pattern (base/services/nfsd/service.c): ServiceMain
 * opens the redirector's control device, sends START with the protocol version,
 * then loops on IOCTL_SMB2_READ and answers every upcall with a completion that
 * carries the same payload (ECHO is the test, design section 9). The control
 * handler reports the stop and sends IOCTL_SMB2_STOP, which wakes the blocked
 * READ (design section 7). The SMB operations come in the next rounds.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#include "mrxsmb.h"

#define SMBC_SERVICE_NAME "smbc"
#define SMBC_DISPLAY_NAME "LiberNT SMB Client Engine"

/* the two NTSTATUS values the completion records carry; psdk/ntstatus.h cannot be
 * included next to windows.h here (every value sits under WIN32_NO_STATUS) */
#define SMBC_STATUS_SUCCESS           0x00000000 /* ntstatus.h:116 */
#define SMBC_STATUS_INVALID_PARAMETER 0xC000000D /* ntstatus.h:343 */

static SERVICE_STATUS_HANDLE g_StatusHandle;
static SERVICE_STATUS g_Status;
static HANDLE g_StopEvent;
static HANDLE g_Device = INVALID_HANDLE_VALUE;

static VOID
SmbcLog(const char *Format, ...)
{
    char Text[512];
    va_list Args;
    int Length;

    va_start(Args, Format);
    Length = _vsnprintf(Text, sizeof(Text), Format, Args);
    va_end(Args);
    if (Length > 0)
    {
        OutputDebugStringA(Text);
        fprintf(stderr, "%s", Text);
    }
}

static BOOL
ReportStatus(DWORD State, DWORD Win32ExitCode, DWORD WaitHint)
{
    static DWORD CheckPoint = 1;

    if (State == SERVICE_START_PENDING || State == SERVICE_STOP_PENDING)
        g_Status.dwControlsAccepted = 0;
    else
        g_Status.dwControlsAccepted = SERVICE_ACCEPT_STOP;
    g_Status.dwCurrentState = State;
    g_Status.dwWin32ExitCode = Win32ExitCode;
    g_Status.dwWaitHint = WaitHint;
    if (State == SERVICE_RUNNING || State == SERVICE_STOPPED)
        g_Status.dwCheckPoint = 0;
    else
        g_Status.dwCheckPoint = CheckPoint++;
    return SetServiceStatus(g_StatusHandle, &g_Status);
}

static VOID
SmbcStopRedirector(VOID)
{
    DWORD Returned = 0;

    if (g_Device != INVALID_HANDLE_VALUE)
        DeviceIoControl(g_Device, IOCTL_SMB2_STOP, NULL, 0, NULL, 0, &Returned, NULL);
}

static VOID WINAPI
ServiceCtrlHandler(DWORD Code)
{
    switch (Code)
    {
    case SERVICE_CONTROL_STOP:
    case SERVICE_CONTROL_SHUTDOWN:
        ReportStatus(SERVICE_STOP_PENDING, NO_ERROR, 0);
        SetEvent(g_StopEvent);
        /* the driver's STOP wakes the main thread blocked in IOCTL_SMB2_READ */
        SmbcStopRedirector();
        return;
    case SERVICE_CONTROL_INTERROGATE:
    default:
        break;
    }
    ReportStatus(g_Status.dwCurrentState, NO_ERROR, 0);
}

/* the engine loop of the skeleton: answer every upcall with its own payload */
static DWORD
EngineLoop(VOID)
{
    PUCHAR UpcallBuffer, CompletionBuffer;
    PSMB2_UPCALL_HEADER Upcall;
    PSMB2_COMPLETION Completion;
    DWORD Returned, Written, Error;

    UpcallBuffer = malloc(SMB2_RDR_MAX_RECORD);
    CompletionBuffer = malloc(SMB2_RDR_MAX_RECORD);
    if (UpcallBuffer == NULL || CompletionBuffer == NULL)
    {
        free(UpcallBuffer);
        free(CompletionBuffer);
        return ERROR_NOT_ENOUGH_MEMORY;
    }

    while (WaitForSingleObject(g_StopEvent, 0) != WAIT_OBJECT_0)
    {
        Returned = 0;
        if (!DeviceIoControl(g_Device, IOCTL_SMB2_READ, NULL, 0, UpcallBuffer, SMB2_RDR_MAX_RECORD, &Returned, NULL))
        {
            Error = GetLastError();
            if (Error == ERROR_NOT_READY)
                break; /* STOP was seen: the driver asks the engine to leave */
            SmbcLog("smbc: READ failed with %lu\n", Error);
            /* ERROR_ACCESS_DENIED is STATUS_USER_APC: the alertable wait was interrupted */
            if (Error != ERROR_ACCESS_DENIED)
                break;
            continue;
        }

        Upcall = (PSMB2_UPCALL_HEADER)UpcallBuffer;
        if (Returned < sizeof(SMB2_UPCALL_HEADER) || Upcall->Size != Returned ||
            Upcall->Version != SMB2_RDR_PROTOCOL_VERSION ||
            Upcall->Data.Offset > Returned || Upcall->Data.Length > Returned - Upcall->Data.Offset)
        {
            SMB2_CANCEL_REQUEST Cancel;

            SmbcLog("smbc: bad upcall record (%lu bytes)\n", Returned);
            Cancel.Size = sizeof(Cancel);
            Cancel.Xid = Upcall->Xid;
            Cancel.Status = SMBC_STATUS_INVALID_PARAMETER;
            Cancel.Reserved = 0;
            Written = 0;
            DeviceIoControl(g_Device, IOCTL_SMB2_CANCEL, &Cancel, sizeof(Cancel), NULL, 0, &Written, NULL);
            continue;
        }

        Completion = (PSMB2_COMPLETION)CompletionBuffer;
        memset(Completion, 0, sizeof(SMB2_COMPLETION));
        Completion->Size = sizeof(SMB2_COMPLETION) + Upcall->Data.Length;
        Completion->Version = SMB2_RDR_PROTOCOL_VERSION;
        Completion->Xid = Upcall->Xid;
        Completion->Status = SMBC_STATUS_SUCCESS;
        Completion->Information = Upcall->Data.Length;
        Completion->Data.Offset = sizeof(SMB2_COMPLETION);
        Completion->Data.Length = Upcall->Data.Length;
        memcpy(Completion + 1, UpcallBuffer + Upcall->Data.Offset, Upcall->Data.Length);

        SmbcLog("smbc: upcall xid %I64u opcode %lu data %lu -> echo\n",
                Upcall->Xid, Upcall->Opcode, Upcall->Data.Length);
        Written = 0;
        if (!DeviceIoControl(g_Device, IOCTL_SMB2_WRITE, CompletionBuffer, Completion->Size, NULL, 0, &Written, NULL))
            SmbcLog("smbc: WRITE xid %I64u failed with %lu\n", Upcall->Xid, GetLastError());
    }

    free(CompletionBuffer);
    free(UpcallBuffer);
    return NO_ERROR;
}

static VOID WINAPI
ServiceMain(DWORD Argc, LPTSTR *Argv)
{
    DWORD Version = SMB2_RDR_PROTOCOL_VERSION;
    DWORD Returned = 0;

    UNREFERENCED_PARAMETER(Argc);
    UNREFERENCED_PARAMETER(Argv);

    g_Status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_Status.dwServiceSpecificExitCode = 0;

    g_StatusHandle = RegisterServiceCtrlHandler(SMBC_SERVICE_NAME, ServiceCtrlHandler);
    if (g_StatusHandle == NULL)
        return;
    if (!ReportStatus(SERVICE_START_PENDING, NO_ERROR, 3000))
        goto out;

    g_StopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (g_StopEvent == NULL)
        goto out;

    g_Device = CreateFile(SMB2_RDR_USER_DEVICE_NAME_A, GENERIC_READ | GENERIC_WRITE,
                          FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (g_Device == INVALID_HANDLE_VALUE)
    {
        SmbcLog("smbc: cannot open %s, error %lu\n", SMB2_RDR_USER_DEVICE_NAME_A, GetLastError());
        goto out;
    }

    SmbcLog("smbc: starting the redirector, protocol version %lu\n", Version);
    if (!DeviceIoControl(g_Device, IOCTL_SMB2_START, &Version, sizeof(Version), NULL, 0, &Returned, NULL))
    {
        SmbcLog("smbc: START failed with %lu\n", GetLastError());
        goto out;
    }

    if (!ReportStatus(SERVICE_RUNNING, NO_ERROR, 0))
        goto out;
    g_Status.dwWin32ExitCode = EngineLoop();

out:
    /* on any exit the driver stops answering for us */
    SmbcStopRedirector();
    if (g_Device != INVALID_HANDLE_VALUE)
    {
        CloseHandle(g_Device);
        g_Device = INVALID_HANDLE_VALUE;
    }
    if (g_StopEvent != NULL)
    {
        CloseHandle(g_StopEvent);
        g_StopEvent = NULL;
    }
    SmbcLog("smbc: stopped\n");
    ReportStatus(SERVICE_STOPPED, g_Status.dwWin32ExitCode, 0);
}

int main(int argc, char **argv)
{
    SERVICE_TABLE_ENTRY DispatchTable[] =
    {
        { SMBC_SERVICE_NAME, (LPSERVICE_MAIN_FUNCTION)ServiceMain },
        { NULL, NULL }
    };

    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    if (!StartServiceCtrlDispatcher(DispatchTable))
    {
        SmbcLog("smbc: StartServiceCtrlDispatcher failed with %lu (the engine is started by the service control manager)\n",
                GetLastError());
        return 1;
    }
    return 0;
}
