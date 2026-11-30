/*
 * PROJECT:     LiberNT SMB client redirector
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     DriverEntry, the mini-redirector dispatch table and the name parser
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 *
 * Registration follows the NFSv4.1 client (nfs41_driver.c:7125-7213). Every
 * mini-redirector callback the skeleton does not need is NULL (RDBSS answers
 * STATUS_NOT_IMPLEMENTED for a NULL entry, rxcontx.h:389-395) or
 * MrxsmbUnimplemented; only the entries RDBSS calls without a NULL check are
 * real. Design: M1a-channel-design.md, sections 2 and 2.1.
 */
#define MINIRDR__NAME "Value is ignored, only fact of definition"
#include <rx.h>
#include <windef.h>
#include <winerror.h>

#define MRXSMB_KERNEL
#include "mrxsmb.h"

#define NTC_SMB2_DEVICE_EXTENSION ((NODE_TYPE_CODE)0xFC10)

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD MrxsmbUnload;

static NTSTATUS NTAPI MrxsmbFsdDispatch(PDEVICE_OBJECT DeviceObject, PIRP Irp);

struct _MINIRDR_DISPATCH MrxsmbDispatch;
PRDBSS_DEVICE_OBJECT MrxsmbDevice;

static NTSTATUS NTAPI
MrxsmbUnimplemented(PRX_CONTEXT RxContext)
{
    UNREFERENCED_PARAMETER(RxContext);
    return STATUS_NOT_IMPLEMENTED;
}

static NTSTATUS NTAPI
MrxsmbStart(PRX_CONTEXT RxContext, PRDBSS_DEVICE_OBJECT Device)
{
    PSMB2_DEVICE_EXTENSION DevExt;

    UNREFERENCED_PARAMETER(RxContext);
    DevExt = (PSMB2_DEVICE_EXTENSION)((PBYTE)Device + sizeof(RDBSS_DEVICE_OBJECT));
    if (DevExt->State == SMB2_RDR_STATE_STARTING)
        DevExt->State = SMB2_RDR_STATE_STARTED;
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbStop(PRX_CONTEXT RxContext, PRDBSS_DEVICE_OBJECT Device)
{
    UNREFERENCED_PARAMETER(RxContext);
    UNREFERENCED_PARAMETER(Device);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbDeallocateForFcb(PMRX_FCB Fcb)
{
    UNREFERENCED_PARAMETER(Fcb);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbDeallocateForFobx(PMRX_FOBX Fobx)
{
    UNREFERENCED_PARAMETER(Fobx);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbFinalizeSrvCall(PMRX_SRV_CALL SrvCall, BOOLEAN Force)
{
    UNREFERENCED_PARAMETER(SrvCall);
    UNREFERENCED_PARAMETER(Force);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbFinalizeNetRoot(PMRX_NET_ROOT NetRoot, PBOOLEAN Force)
{
    UNREFERENCED_PARAMETER(NetRoot);
    UNREFERENCED_PARAMETER(Force);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbFinalizeVNetRoot(PMRX_V_NET_ROOT VirtualNetRoot, PBOOLEAN Force)
{
    UNREFERENCED_PARAMETER(VirtualNetRoot);
    UNREFERENCED_PARAMETER(Force);
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI
MrxsmbSrvCallWinnerNotify(PMRX_SRV_CALL SrvCall, BOOLEAN ThisMinirdrIsTheWinner, PVOID RecommunicateContext)
{
    UNREFERENCED_PARAMETER(SrvCall);
    UNREFERENCED_PARAMETER(ThisMinirdrIsTheWinner);
    UNREFERENCED_PARAMETER(RecommunicateContext);
    return STATUS_SUCCESS;
}

/* no SMB yet: answer every server with STATUS_NOT_IMPLEMENTED so MUP moves on */
static VOID NTAPI
MrxsmbCreateSrvCallWorker(PVOID Context)
{
    PMRX_SRVCALL_CALLBACK_CONTEXT CallbackContext = Context;

    CallbackContext->Status = STATUS_NOT_IMPLEMENTED;
    CallbackContext->SrvCalldownStructure->CallBack(CallbackContext);
}

static NTSTATUS NTAPI
MrxsmbCreateSrvCall(PMRX_SRV_CALL SrvCall, PMRX_SRVCALL_CALLBACK_CONTEXT CallbackContext)
{
    NTSTATUS status;

    UNREFERENCED_PARAMETER(SrvCall);
    if (IoGetCurrentProcess() == RxGetRDBSSProcess())
    {
        MrxsmbCreateSrvCallWorker(CallbackContext);
    }
    else
    {
        /* RDBSS wants the callback from one of its own threads (nfs41_driver.c:2667-2689) */
        status = RxDispatchToWorkerThread(MrxsmbDevice, DelayedWorkQueue, MrxsmbCreateSrvCallWorker, CallbackContext);
        if (status != STATUS_SUCCESS)
        {
            CallbackContext->Status = status;
            CallbackContext->SrvCalldownStructure->CallBack(CallbackContext);
        }
    }
    /* RDBSS expects STATUS_PENDING (rxce.c:1344-1346) */
    return STATUS_PENDING;
}

/* design section 2.2: '\\share' out of [\;X:<id>][\][\]server[\share[\path]] */
static VOID NTAPI
MrxsmbExtractNetRootName(IN PUNICODE_STRING FilePathName,
                         IN PMRX_SRV_CALL SrvCall,
                         OUT PUNICODE_STRING NetRootName,
                         OUT PUNICODE_STRING RestOfName OPTIONAL)
{
    UNICODE_STRING Given, Known;
    PWCH w, wend, s, send, share;

    RtlZeroMemory(NetRootName, sizeof(UNICODE_STRING));
    if (RestOfName != NULL)
        RtlZeroMemory(RestOfName, sizeof(UNICODE_STRING));
    w = FilePathName->Buffer;
    if (w == NULL)
        return;
    wend = w + FilePathName->Length / sizeof(WCHAR);

    /* 1. a provider prefix '\;...' ends at its closing separator */
    if (wend - w >= 2 && w[0] == OBJ_NAME_PATH_SEPARATOR && w[1] == L';')
    {
        w += 2;
        while (w < wend && *w != OBJ_NAME_PATH_SEPARATOR)
            w++;
    }
    /* 2. leading separators: \\server\share, \server\share and server\share alike */
    while (w < wend && *w == OBJ_NAME_PATH_SEPARATOR)
        w++;
    /* 3. the server: the SRVCALL's own name when it is there, else the first component */
    s = NULL;
    send = NULL;
    if (SrvCall->pSrvCallName != NULL)
    {
        s = SrvCall->pSrvCallName->Buffer;
        send = s + SrvCall->pSrvCallName->Length / sizeof(WCHAR);
        while (s < send && *s == OBJ_NAME_PATH_SEPARATOR)
            s++;
    }
    if (s < send)
    {
        Given.Length = Given.MaximumLength = (USHORT)((PBYTE)send - (PBYTE)s);
        Known.Length = Known.MaximumLength = Given.Length;
        Given.Buffer = w;
        Known.Buffer = s;
        if ((ULONG)(wend - w) * sizeof(WCHAR) >= Given.Length &&
            RtlCompareUnicodeString(&Given, &Known, TRUE) == 0)
            w += send - s;
    }
    if (w < wend && *w != OBJ_NAME_PATH_SEPARATOR)
        while (w < wend && *w != OBJ_NAME_PATH_SEPARATOR)
            w++;
    /* 4. the share: one separator plus the next component; empty for a bare server */
    share = w;
    if (w < wend && *w == OBJ_NAME_PATH_SEPARATOR)
        w++;
    while (w < wend && *w != OBJ_NAME_PATH_SEPARATOR)
        w++;
    NetRootName->Buffer = share;
    NetRootName->Length = NetRootName->MaximumLength = (USHORT)((PBYTE)w - (PBYTE)share);
    if (RestOfName != NULL)
    {
        RestOfName->Buffer = w;
        RestOfName->Length = RestOfName->MaximumLength = (USHORT)((PBYTE)wend - (PBYTE)w);
    }
}

static VOID
MrxsmbInitDispatch(VOID)
{
    ULONG i;

    RtlZeroMemory(&MrxsmbDispatch, sizeof(MINIRDR_DISPATCH));
    MrxsmbDispatch.NodeTypeCode = RDBSS_NTC_MINIRDR_DISPATCH;
    MrxsmbDispatch.NodeByteSize = sizeof(MINIRDR_DISPATCH);

    /* no NET_ROOT, V_NET_ROOT, FCB or FOBX extensions until the session table arrives */
    MrxsmbDispatch.MRxFlags = 0;
    MrxsmbDispatch.MRxSrvCallSize = 0;
    MrxsmbDispatch.MRxNetRootSize = 0;
    MrxsmbDispatch.MRxVNetRootSize = 0;
    MrxsmbDispatch.MRxFcbSize = 0;
    MrxsmbDispatch.MRxSrvOpenSize = 0;
    MrxsmbDispatch.MRxFobxSize = 0;

    /* start/stop and the control device */
    MrxsmbDispatch.MRxStart = MrxsmbStart;
    MrxsmbDispatch.MRxStop = MrxsmbStop;
    MrxsmbDispatch.MRxDevFcbXXXControlFile = MrxsmbDeviceControl;

    /* name resolution: RDBSS calls these without a NULL check (rxce.c:1343, 3971) */
    MrxsmbDispatch.MRxCreateSrvCall = MrxsmbCreateSrvCall;
    MrxsmbDispatch.MRxSrvCallWinnerNotify = MrxsmbSrvCallWinnerNotify;
    MrxsmbDispatch.MRxExtractNetRootName = MrxsmbExtractNetRootName;
    MrxsmbDispatch.MRxFinalizeSrvCall = MrxsmbFinalizeSrvCall;
    MrxsmbDispatch.MRxFinalizeNetRoot = MrxsmbFinalizeNetRoot;
    MrxsmbDispatch.MRxFinalizeVNetRoot = MrxsmbFinalizeVNetRoot;
    MrxsmbDispatch.MRxDeallocateForFcb = MrxsmbDeallocateForFcb;
    MrxsmbDispatch.MRxDeallocateForFobx = MrxsmbDeallocateForFobx;

    /* everything a create would reach answers STATUS_NOT_IMPLEMENTED */
    MrxsmbDispatch.MRxCreate = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxCollapseOpen = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxShouldTryToCollapseThisOpen = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxFlush = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxZeroExtend = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxTruncate = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxCleanupFobx = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxCloseSrvOpen = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxQueryDirectory = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxQueryFileInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxSetFileInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxSetFileInfoAtCleanup = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxQueryEaInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxSetEaInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxQuerySdInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxSetSdInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxQueryQuotaInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxSetQuotaInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxQueryVolumeInfo = MrxsmbUnimplemented;
    MrxsmbDispatch.MRxSetVolumeInfo = MrxsmbUnimplemented;
    for (i = 0; i <= LOWIO_OP_MAXIMUM; i++)
        MrxsmbDispatch.MRxLowIOSubmit[i] = MrxsmbUnimplemented;

    /* the rest stays NULL: every caller is a guarded MINIRDR_CALL (rxcontx.h:389-395) */
}

static NTSTATUS NTAPI
MrxsmbFsdDispatch(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION IrpSp = IoGetCurrentIrpStackLocation(Irp);
    PSMB2_DEVICE_EXTENSION DevExt;

    if (DeviceObject != (PDEVICE_OBJECT)MrxsmbDevice)
    {
        Irp->IoStatus.Status = STATUS_INVALID_DEVICE_REQUEST;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return STATUS_INVALID_DEVICE_REQUEST;
    }

    /* the engine's handle went away without STOP: fail what it left pending */
    if (IrpSp->MajorFunction == IRP_MJ_CLEANUP && IrpSp->FileObject != NULL)
    {
        DevExt = (PSMB2_DEVICE_EXTENSION)((PBYTE)DeviceObject + sizeof(RDBSS_DEVICE_OBJECT));
        if (DevExt->EngineFileObject == IrpSp->FileObject)
        {
            DevExt->EngineFileObject = NULL;
            Smb2ChannelEngineGone(&DevExt->Channel);
        }
    }

    return RxFsdDispatch((PRDBSS_DEVICE_OBJECT)DeviceObject, Irp);
}

NTSTATUS NTAPI
DriverEntry(IN PDRIVER_OBJECT DriverObject, IN PUNICODE_STRING RegistryPath)
{
    NTSTATUS status;
    UNICODE_STRING DeviceName, ShadowName;
    PSMB2_DEVICE_EXTENSION DevExt;
    ULONG i;

    status = RxDriverEntry(DriverObject, RegistryPath);
    if (status != STATUS_SUCCESS)
        return status;

    MrxsmbInitDispatch();
    RtlInitUnicodeString(&DeviceName, SMB2_RDR_DEVICE_NAME);

    status = RxRegisterMinirdr(&MrxsmbDevice, DriverObject, &MrxsmbDispatch,
                               RX_REGISTERMINI_FLAG_DONT_PROVIDE_MAILSLOTS, &DeviceName,
                               sizeof(SMB2_DEVICE_EXTENSION),
                               FILE_DEVICE_NETWORK_FILE_SYSTEM, FILE_REMOTE_DEVICE);
    if (status != STATUS_SUCCESS)
        return status;

    DevExt = (PSMB2_DEVICE_EXTENSION)((PBYTE)MrxsmbDevice + sizeof(RDBSS_DEVICE_OBJECT));
    DevExt->NodeTypeCode = NTC_SMB2_DEVICE_EXTENSION;
    DevExt->NodeByteSize = sizeof(SMB2_DEVICE_EXTENSION);
    DevExt->DeviceObject = MrxsmbDevice;
    DevExt->State = SMB2_RDR_STATE_NOT_STARTED;
    Smb2ChannelInitialize(&DevExt->Channel);

    RtlInitUnicodeString(&ShadowName, SMB2_RDR_SHADOW_DEVICE_NAME);
    status = IoCreateSymbolicLink(&ShadowName, &DeviceName);
    if (status != STATUS_SUCCESS)
        goto out_unregister;

    DriverObject->DriverUnload = MrxsmbUnload;
    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; i++)
        DriverObject->MajorFunction[i] = MrxsmbFsdDispatch;
    return STATUS_SUCCESS;

out_unregister:
    RxUnregisterMinirdr(MrxsmbDevice);
    return status;
}

VOID NTAPI
MrxsmbUnload(IN PDRIVER_OBJECT DriverObject)
{
    PSMB2_DEVICE_EXTENSION DevExt;
    PRX_CONTEXT RxContext;
    UNICODE_STRING ShadowName;

    DevExt = (PSMB2_DEVICE_EXTENSION)((PBYTE)MrxsmbDevice + sizeof(RDBSS_DEVICE_OBJECT));
    /* a reader blocked in IOCTL_SMB2_READ must not wait past the driver */
    Smb2ChannelEngineGone(&DevExt->Channel);
    DevExt->Channel.Stopping = TRUE;
    KeSetEvent(&DevExt->Channel.UpcallEvent, IO_NO_INCREMENT, FALSE);

    RxContext = RxCreateRxContext(NULL, MrxsmbDevice, RX_CONTEXT_FLAG_IN_FSP);
    if (RxContext != NULL)
    {
        RxStopMinirdr(RxContext, &RxContext->PostRequest);
        RxDereferenceAndDeleteRxContext(RxContext);
    }

    RtlInitUnicodeString(&ShadowName, SMB2_RDR_SHADOW_DEVICE_NAME);
    IoDeleteSymbolicLink(&ShadowName);
    RxUnload(DriverObject);
}
