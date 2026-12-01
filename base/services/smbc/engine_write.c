/*
 * PROJECT:     LiberNT SMB client engine
 * LICENSE:     See COPYING in the top-level directory
 * PURPOSE:     The WRITE upcall: smb2_cmd_write_async on the open's handle
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 *
 * The chunk is the record's data section (ops_write.c) and is handed to the library as it
 * is (pass_buf_ownership 0: the record outlives the command); the reply's count is the
 * completion: a ULONG in its data, and its Information. Design: section 20. Modelled on
 * SmbcEngineRead (engine.c:764).
 */
#include "engine_core.h"

NTSTATUS
SmbcEngineWrite(PSMB2_UPCALL_HEADER Upcall, const SMB2_WRITE_PARAMS *Params, PULONG Written)
{
    PSMBC_OPEN Open = SmbcCoreOpenById(Upcall->Handle);
    PSMBC_SESSION Session = SmbcCoreSessionById(Upcall->Session);
    struct smb2_write_request Request;
    struct smb2_write_reply *Reply;
    struct smb2_pdu *Pdu;
    SMBC_CORE_CB Cb;
    NTSTATUS Status;

    *Written = 0;
    if (Open == NULL || Session == NULL)
        return SMBC_STATUS_FILE_CLOSED;
    if (Upcall->Data.Length != Params->Length)
        return SMBC_STATUS_INVALID_PARAMETER;

    EnterCriticalSection(&Session->Lock);
    RtlZeroMemory(&Request, sizeof(Request));
    Request.length = Params->Length;
    Request.offset = Params->ByteOffset.QuadPart;
    Request.buf = (const uint8_t *)((PUCHAR)Upcall + Upcall->Data.Offset);
    memcpy(Request.file_id, Open->FileId, 16);
    Request.flags = (Params->Flags & SMB2_WRITE_FLAG_WRITE_THROUGH) ? SMB2_WRITEFLAG_WRITE_THROUGH : 0;
    RtlZeroMemory(&Cb, sizeof(Cb));
    if (smb2_select_tree_id(Session->Ctx, Open->TreeId) == 0)
    {
        Pdu = smb2_cmd_write_async(Session->Ctx, &Request, 0, SmbcCoreCallback, &Cb);
        Status = SmbcCoreCommand(Session, Pdu, &Cb, Upcall->TimeoutMs ? Upcall->TimeoutMs : SMB2_RDR_BUDGET_MS);
    }
    else
        Status = SMBC_STATUS_INVALID_NETWORK_RESPONSE;
    if (Status != SMBC_STATUS_SUCCESS)
    {
        SmbcLog("smbc: WRITE handle %I64u offset %I64d length %lu failed %08lX\n", Upcall->Handle,
                Params->ByteOffset.QuadPart, Params->Length, (ULONG)Status);
        LeaveCriticalSection(&Session->Lock);
        return Status;
    }
    Reply = Cb.Data;
    *Written = Reply != NULL ? Reply->count : Params->Length;
    if (*Written > Params->Length)
        *Written = Params->Length;
    SmbcLog("smbc: WRITE handle %I64u offset %I64d length %lu -> %lu\n", Upcall->Handle,
            Params->ByteOffset.QuadPart, Params->Length, *Written);
    LeaveCriticalSection(&Session->Lock);
    return SMBC_STATUS_SUCCESS;
}
