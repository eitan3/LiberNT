/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     A FAT entry that changes while its sector is written reaches every FAT on the disk
 * COPYRIGHT:   Copyright 2027 LiberNT
 */

#include "drivers/filesystems/fastfat/fatprocs.h"
#include "drivers/filesystems/fastfat/allocsup.c"
#undef BugCheckFileId
#undef Dbg
#include "drivers/filesystems/fastfat/write.c"
#include <hostrt.h>

#define SECTOR 512
#define FAT_SECTORS 24
#define FATS 2
#define FIRST 100

FAT_DATA FatData;
LOGICAL FatDiskAccountingEnabled;

static VCB Vcb;
static FILE_SYSTEM_STATISTICS HostStatistics[1];
static FCB Fcb;
static IRP_CONTEXT Context, WriterContext;
static FILE_OBJECT VolumeFile;
static UCHAR Cache[(1 + FAT_SECTORS) * SECTOR] __attribute__((aligned(PAGE_SIZE)));
static UCHAR Disk[FATS][(1 + FAT_SECTORS) * SECTOR];
static BOOLEAN Marked[1 + FAT_SECTORS], CacheDirty, WriteBeforeStore, MarkRaises, Run;
static ULONG Bits, Writes, Changes, FreeMap[1];
static FAT_WINDOW Window;
static NTSTATUS DiskStatus, DiskRaises;
static VOID (*DuringWrite)(VOID);

static VOID WriteBack(VOID);

BOOLEAN FatAddMcbEntry(PVCB Volume, PLARGE_MCB Mcb, VBO Vbo, LBO Lbo, ULONG Length)
{
    HOST_CHECK(Volume == &Vcb && Mcb == &Vcb.DirtyFatMcb && Vbo == (VBO)Lbo && !(Vbo % SECTOR) && Vbo);
    HOST_CHECK(Vbo + Length <= sizeof(Cache));
    if (MarkRaises)
    {
        MarkRaises = FALSE;
        ExRaiseStatus(STATUS_INSUFFICIENT_RESOURCES);
    }
    for (Lbo = Vbo; Lbo < Vbo + Length; Lbo += SECTOR)
        Marked[Lbo / SECTOR] = TRUE;
    if (WriteBeforeStore)
    {
        WriteBeforeStore = FALSE;
        WriteBack();
    }
    return TRUE;
}

VOID FatRemoveMcbEntry(PVCB Volume, PLARGE_MCB Mcb, VBO Vbo, ULONG Length)
{
    HOST_CHECK(Volume == &Vcb && Mcb == &Vcb.DirtyFatMcb && Vbo + Length <= sizeof(Cache));
    for (; Length; Vbo += SECTOR, Length -= SECTOR)
        Marked[Vbo / SECTOR] = FALSE;
}

BOOLEAN FatLookupMcbEntry(PVCB Volume, PLARGE_MCB Mcb, VBO Vbo, PLBO Lbo, PULONG Length, PULONG Index)
{
    ULONG Sector = Vbo / SECTOR, End = Sector;

    HOST_CHECK(Volume == &Vcb && Mcb == &Vcb.DirtyFatMcb && Index == NULL);
    while (End < RTL_NUMBER_OF(Marked) && Marked[End] == Marked[Sector])
        End++;
    if (Sector >= RTL_NUMBER_OF(Marked) || (!Marked[Sector] && End == RTL_NUMBER_OF(Marked)))
        return FALSE;
    *Lbo = Marked[Sector] ? Vbo : 0;
    *Length = End * SECTOR - Vbo;
    return TRUE;
}

BOOLEAN NTAPI FsRtlIsNtstatusExpected(NTSTATUS Status) { return TRUE; }
NTSTATUS NTAPI FsRtlNormalizeNtstatus(NTSTATUS Status, NTSTATUS Generic) { return Status; }
ULONG NTAPI FsRtlNumberOfRunsInLargeMcb(PLARGE_MCB Mcb) { return 0; }
PIRP NTAPI IoGetTopLevelIrp(VOID) { return NULL; }
VOID NTAPI CcUnpinData(PVOID Bcb) { HOST_CHECK(Bcb == Cache); }
VOID NTAPI CcSetDirtyPinnedData(PVOID Bcb, PLARGE_INTEGER Lsn) { HOST_CHECK(Bcb == Cache && !Lsn); CacheDirty = TRUE; }
VOID FatWaitSync(PIRP_CONTEXT IrpContext) { HOST_CHECK(IrpContext == &WriterContext); }
VOID FatCompleteRequest_Real(PIRP_CONTEXT IrpContext, PIRP Irp, NTSTATUS Status) { Irp->IoStatus.Status = Status; }

VOID FatPrepareWriteVolumeFile(PIRP_CONTEXT IrpContext, PVCB Volume, VBO Offset, ULONG Length, PBCB *Bcb, PVOID *Buffer,
                               BOOLEAN Reversible, BOOLEAN Zero)
{
    HOST_CHECK(Volume == &Vcb && !Zero && Offset < sizeof(Cache));
    *Bcb = (PBCB)Cache;
    *Buffer = Cache + Offset;
    DbgDoit(IrpContext->PinCount++)
    CacheDirty = TRUE;
}

TYPE_OF_OPEN FatDecodeFileObject(PFILE_OBJECT Object, PVCB *Volume, PFCB *File, PCCB *Ccb)
{
    HOST_CHECK(Object == &VolumeFile);
    *Volume = &Vcb;
    *File = &Fcb;
    *Ccb = NULL;
    return VirtualVolumeFile;
}

/* The disk takes one FAT after the other, each with what the page holds at that time */
VOID FatMultipleAsync(PIRP_CONTEXT IrpContext, PVCB Volume, PIRP Irp, ULONG Count, PIO_RUN Runs)
{
    ULONG Fat, FatBytes = FAT_SECTORS * SECTOR;

    HOST_CHECK(Volume == &Vcb && Count == FATS);
    Writes++;
    if (DiskRaises)
        ExRaiseStatus(DiskRaises);
    for (Fat = 0; Fat < Count; Fat++)
    {
        HOST_CHECK(Runs[Fat].Lbo == (LBO)Runs[Fat].Vbo + Fat * FatBytes && Runs[Fat].Vbo == Runs[Fat].Offset);
        if (NT_SUCCESS(DiskStatus))
            RtlCopyMemory(Disk[Fat] + Runs[Fat].Vbo, Cache + Runs[Fat].Offset, Runs[Fat].ByteCount);
        if (!Fat && DuringWrite)
        {
            VOID (*Hook)(VOID) = DuringWrite;

            DuringWrite = NULL;
            HOST_CHECK(ExIsResourceAcquiredExclusiveLite(&Vcb.DirtyFatResource));
            Hook();
        }
    }
    Irp->IoStatus.Status = DiskStatus;
}

/* The cache manager clears its own mark, and sets it again when the write fails */
static VOID WriteBack(VOID)
{
    PIRP Irp = HostAllocateIrp(1);
    PIO_STACK_LOCATION Stack = IoGetCurrentIrpStackLocation(Irp);
    volatile NTSTATUS Status = STATUS_SUCCESS;

    HOST_CHECK(CacheDirty);
    CacheDirty = FALSE;
    Irp->Flags = IRP_PAGING_IO | IRP_NOCACHE;
    Stack->MajorFunction = IRP_MJ_WRITE;
    Stack->FileObject = &VolumeFile;
    Stack->Parameters.Write.Length = sizeof(Cache);
    RtlZeroMemory(&WriterContext, sizeof(WriterContext));
    WriterContext.Flags = IRP_CONTEXT_FLAG_WAIT;
    _SEH2_TRY
    {
        Status = FatCommonWrite(&WriterContext, Irp);
    }
    _SEH2_EXCEPT(EXCEPTION_EXECUTE_HANDLER)
    {
        Status = _SEH2_GetExceptionCode();
    }
    _SEH2_END;
    HOST_CHECK(!ExIsResourceAcquiredExclusiveLite(&Vcb.DirtyFatResource));
    HOST_CHECK(Status == (DiskRaises ? DiskRaises : DiskStatus));
    if (!NT_SUCCESS(Status))
        CacheDirty = TRUE;
}

static VOID Change(VOID)
{
    ULONG Cluster = FIRST + Changes++ * (Run ? 300 : 1);

    if (Run)
        FatSetFatRun(&Context, &Vcb, Cluster, 280, TRUE);
    else
        FatSetFatEntry(&Context, &Vcb, Cluster, 0x123);
    HOST_CHECK(!Context.PinCount);
}

static VOID Begin(VOID)
{
    RtlZeroMemory(&Vcb, sizeof(Vcb));
    RtlZeroMemory(&Context, sizeof(Context));
    RtlZeroMemory(Cache, sizeof(Cache));
    RtlZeroMemory(Disk, sizeof(Disk));
    RtlZeroMemory(Marked, sizeof(Marked));
    Context.Flags = IRP_CONTEXT_FLAG_WAIT;
    FatData.NumberProcessors = 1;
    Vcb.Statistics = HostStatistics;
    Vcb.Bpb.BytesPerSector = SECTOR;
    Vcb.Bpb.ReservedSectors = 1;
    Vcb.Bpb.Fats = FATS;
    Vcb.Bpb.SectorsPerFat = FAT_SECTORS;
    Vcb.AllocationSupport.LogOfBytesPerSector = 9;
    Vcb.AllocationSupport.FatIndexBitSize = (UCHAR)Bits;
    Vcb.AllocationSupport.NumberOfClusters = 1500;
    ExInitializeResourceLite(&Vcb.DirtyFatResource);
    ExInitializeFastMutex(&Vcb.FreeClusterBitMapMutex);
    RtlInitializeBitMap(&Vcb.FreeClusterBitMap, FreeMap, 32);
    RtlSetAllBits(&Vcb.FreeClusterBitMap);
    Vcb.CurrentWindow = &Window;
    CacheDirty = WriteBeforeStore = MarkRaises = FALSE;
    DuringWrite = NULL;
    DiskStatus = DiskRaises = STATUS_SUCCESS;
    Changes = Writes = 0;
}

static VOID CheckDisk(const char *Name)
{
    ULONG Fat, Tries;

    for (Tries = 0; CacheDirty && Tries < 3; Tries++)
        WriteBack();
    HOST_CHECK(!CacheDirty);
    for (Fat = 0; Fat < FATS; Fat++)
        HOST_CHECK_MSG(!memcmp(Disk[Fat] + SECTOR, Cache + SECTOR, FAT_SECTORS * SECTOR), "FAT%u, %s, %s: copy %u is old",
                       Bits, Run ? "run" : "entry", Name, Fat + 1);
}

static VOID CheckAll(VOID)
{
    ULONG Before;

    Begin();
    Change();
    DuringWrite = Change;
    CheckDisk("a change in a write");
    HOST_CHECK(Changes == 2);

    Begin();
    WriteBeforeStore = TRUE;
    Change();
    CheckDisk("a write in a change");

    Begin();
    Change();
    DiskStatus = STATUS_IO_DEVICE_ERROR;
    WriteBack();
    DiskStatus = STATUS_SUCCESS;
    CheckDisk("a write that failed");

    Begin();
    Change();
    DiskRaises = STATUS_INSUFFICIENT_RESOURCES;
    WriteBack();
    DiskRaises = STATUS_SUCCESS;
    CheckDisk("a write that raised");

    /* No memory to mark the sectors again: the next writer still gets its turn, and a new change of them is written */
    Begin();
    Change();
    DiskRaises = STATUS_INSUFFICIENT_RESOURCES;
    MarkRaises = TRUE;
    WriteBack();
    HOST_CHECK(!MarkRaises);
    DiskRaises = STATUS_SUCCESS;
    Changes = 0;
    Change();
    CheckDisk("a write without memory for the marks");

    /* A page without changes is not written */
    Before = Writes;
    CacheDirty = TRUE;
    WriteBack();
    HOST_CHECK(Writes == Before);
}

int main(void)
{
    static const ULONG Kinds[] = { 12, 16, 32 };
    ULONG Kind;

    KeEnterCriticalRegion();

    for (Kind = 0; Kind < RTL_NUMBER_OF(Kinds); Kind++)
    {
        Bits = Kinds[Kind];
        for (Run = FALSE;; Run = TRUE)
        {
            CheckAll();
            if (Run)
                break;
        }
    }
    return HOST_CHECK_DONE();
}
