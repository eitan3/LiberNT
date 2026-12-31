/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     When a driver with a test signature loads, and what the kernel reports about it
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <mm/nt/mint.h>

static KUSER_SHARED_DATA TestSharedData;
#undef SharedUserData
#define SharedUserData (&TestSharedData)
#define MmWriteableSharedUserData (&TestSharedData)

#include "ntos/ex/exfirmware.c"
#undef NDEBUG
#include "ntos/mm/nt/ntcidriver.c"
#include <hostrt.h>

BOOLEAN KdDebuggerEnabled, KdDebuggerNotPresent = TRUE;
LIST_ENTRY PsLoadedModuleList = { &PsLoadedModuleList, &PsLoadedModuleList };
ERESOURCE PsLoadedModuleResource;
ULONG_PTR PsNtosImageBase;
POBJECT_TYPE IoFileObjectType;

static UCHAR FakeFile[64], ControlBuffer[sizeof(MI_CONTROL_AREA)], SectionBuffer[sizeof(MI_SECTION_OBJECT)];
static LONG FileState;
static BOOLEAN TestSigned;
static NTSTATUS TestStatus;
static ULONG TestQueries;
static NTSTATUS VariableStatus;
static UCHAR VariableValue[2];
static ULONG VariableLength;

NTSTATUS NTAPI HalGetEnvironmentVariableEx(PWSTR Name, LPCGUID Vendor, PVOID Value, PULONG Length, PULONG Attributes)
{
    (void)Vendor; (void)Attributes;
    HOST_CHECK(Name[0] == L'S' && Name[6] == L'B');
    if (NT_SUCCESS(VariableStatus))
        RtlCopyMemory(Value, VariableValue, min(*Length, VariableLength));
    *Length = VariableLength;
    return VariableStatus;
}

static void StartFirmware(FIRMWARE_TYPE Type, NTSTATUS Status, UCHAR Value, ULONG Length)
{
    ExpFirmwareType = Type;
    VariableStatus = Status;
    VariableValue[0] = Value;
    VariableLength = Length;
    TestSharedData.DbgSecureBootEnabled = 0;
    ExpInitializeSecureBoot();
}

NTSTATUS NTAPI ZwOpenFile(PHANDLE File, ACCESS_MASK Access, POBJECT_ATTRIBUTES Attributes, PIO_STATUS_BLOCK IoStatus, ULONG Share, ULONG Options)
{
    (void)Access; (void)Attributes; (void)IoStatus; (void)Share; (void)Options;
    *File = (HANDLE)FakeFile;
    return STATUS_SUCCESS;
}

NTSTATUS NTAPI ObReferenceObjectByHandle(HANDLE Handle, ACCESS_MASK Access, POBJECT_TYPE Type, KPROCESSOR_MODE Mode, PVOID *Object, POBJECT_HANDLE_INFORMATION Information)
{
    (void)Access; (void)Type; (void)Mode; (void)Information;
    *Object = Handle;
    return STATUS_SUCCESS;
}

LONG_PTR FASTCALL ObfDereferenceObject(PVOID Object)
{
    HOST_CHECK(Object == FakeFile);
    return 0;
}

NTSTATUS NTAPI ZwClose(HANDLE Handle)
{
    HOST_CHECK(Handle == (HANDLE)FakeFile);
    return STATUS_SUCCESS;
}

NTSTATUS MiQueryImageSigning(PFILE_OBJECT FileObject, PLONG SigningState, PLONG StateOut)
{
    HOST_CHECK(FileObject == (PFILE_OBJECT)FakeFile);
    *SigningState = *StateOut = FileState;
    return STATUS_SUCCESS;
}

NTSTATUS MiVerifyTestImageSigning(PFILE_OBJECT FileObject, PBOOLEAN VerifiedOut)
{
    HOST_CHECK(FileObject == (PFILE_OBJECT)FakeFile);
    TestQueries++;
    *VerifiedOut = NT_SUCCESS(TestStatus) && TestSigned;
    return TestStatus;
}

NTSTATUS MiVerifyImageSigning(PFILE_OBJECT FileObject, PBOOLEAN VerifiedOut)
{
    HOST_CHECK(FileObject == (PFILE_OBJECT)FakeFile);
    *VerifiedOut = FileState == MI_IMAGE_SIGNING_VERIFIED;
    return STATUS_SUCCESS;
}

PVOID NTAPI ExAllocatePoolWithTag(POOL_TYPE Type, SIZE_T Bytes, ULONG Tag)
{
    (void)Type; (void)Tag;
    return malloc(Bytes);
}

VOID NTAPI ExFreePoolWithTag(PVOID Buffer, ULONG Tag)
{
    (void)Tag;
    free(Buffer);
}

BOOLEAN NTAPI ExAcquireResourceSharedLite(PERESOURCE Resource, BOOLEAN Wait)
{
    (void)Resource; (void)Wait;
    return TRUE;
}

VOID FASTCALL ExReleaseResourceLite(PERESOURCE Resource)
{
    (void)Resource;
}

static NTSTATUS Load(LONG State, BOOLEAN Signed)
{
    static const UNICODE_STRING Name = RTL_CONSTANT_STRING(L"\\test.sys");
    PMI_CONTROL_AREA Control = (PMI_CONTROL_AREA)ControlBuffer;
    PMI_SECTION_OBJECT Section = (PMI_SECTION_OBJECT)SectionBuffer;
    NTSTATUS Status;

    RtlZeroMemory(ControlBuffer, sizeof(ControlBuffer));
    RtlZeroMemory(SectionBuffer, sizeof(SectionBuffer));
    Control->Image = TRUE;
    Control->FileObject = (PFILE_OBJECT)FakeFile;
    Section->Control = Control;
    FileState = State;
    TestSigned = Signed;
    TestQueries = 0;
    Status = MiValidateDriverSigning((PSECTION)Section, &Name);
    HOST_CHECK(MiIntegrityChecksDisabled || Control->SigningState == State);
    return Status;
}

/* The loader brings boot drivers in unchecked, so only the reported state can tell about them */
static ULONG StartWithBootDriver(LONG State, BOOLEAN Signed)
{
    static KLDR_DATA_TABLE_ENTRY Driver;
    ULONG Options;

    RtlInitUnicodeString(&Driver.FullDllName, L"\\boot.sys");
    Driver.DllBase = FakeFile;
    InsertTailList(&PsLoadedModuleList, &Driver.InLoadOrderLinks);
    FileState = State;
    TestSigned = Signed;
    MiBootImageState = MI_BOOT_IMAGES_UNKNOWN;
    Options = MmQueryCodeIntegrityOptions();
    RemoveEntryList(&Driver.InLoadOrderLinks);
    MiBootImageState = MI_BOOT_IMAGES_UNKNOWN;
    return Options;
}

int main(void)
{
    static const struct { NTSTATUS Status; UCHAR Value; ULONG Length; } Unknown[] =
    {
        { STATUS_NOT_IMPLEMENTED, 0, 1 }, { STATUS_UNSUCCESSFUL, 0, 1 }, { STATUS_ACCESS_DENIED, 0, 1 },
        { STATUS_BUFFER_TOO_SMALL, 0, 2 }, { STATUS_SUCCESS, 0, 0 }, { STATUS_SUCCESS, 2, 1 }
    };
    ULONG Index;

    TestStatus = STATUS_SUCCESS;
    StartFirmware(FirmwareTypeBios, STATUS_NOT_IMPLEMENTED, 0, 0);

    MmInitializeCodeIntegrity(FALSE, FALSE);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_VERIFIED, FALSE) == STATUS_SUCCESS);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_INVALID_IMAGE_HASH && TestQueries == 0);
    HOST_CHECK(MmQueryCodeIntegrityOptions() == CODEINTEGRITY_OPTION_ENABLED);
    HOST_CHECK(StartWithBootDriver(MI_IMAGE_SIGNING_VERIFIED, FALSE) == CODEINTEGRITY_OPTION_ENABLED);
    HOST_CHECK(StartWithBootDriver(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == 0);

    MmInitializeCodeIntegrity(FALSE, TRUE);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_VERIFIED, FALSE) == STATUS_SUCCESS && TestQueries == 0);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_SUCCESS && TestQueries == 1);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, FALSE) == STATUS_INVALID_IMAGE_HASH && TestQueries == 1);
    HOST_CHECK(MmQueryCodeIntegrityOptions() == (CODEINTEGRITY_OPTION_ENABLED | CODEINTEGRITY_OPTION_TESTSIGN));
    HOST_CHECK(StartWithBootDriver(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == (CODEINTEGRITY_OPTION_ENABLED | CODEINTEGRITY_OPTION_TESTSIGN));
    HOST_CHECK(StartWithBootDriver(MI_IMAGE_SIGNING_UNVERIFIED, FALSE) == CODEINTEGRITY_OPTION_TESTSIGN);
    TestStatus = STATUS_INSUFFICIENT_RESOURCES;
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_INSUFFICIENT_RESOURCES);
    TestStatus = STATUS_SUCCESS;

    StartFirmware(FirmwareTypeUefi, STATUS_SUCCESS, 1, 1);
    HOST_CHECK(TestSharedData.DbgSecureBootEnabled == 1);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_VERIFIED, FALSE) == STATUS_SUCCESS);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_INVALID_IMAGE_HASH && TestQueries == 0);
    HOST_CHECK(MmQueryCodeIntegrityOptions() == CODEINTEGRITY_OPTION_ENABLED);

    StartFirmware(FirmwareTypeUefi, STATUS_SUCCESS, 0, 1);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_SUCCESS && !TestSharedData.DbgSecureBootEnabled);
    StartFirmware(FirmwareTypeUefi, STATUS_VARIABLE_NOT_FOUND, 0, 0);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_SUCCESS && !TestSharedData.DbgSecureBootEnabled);

    /* Whether Secure Boot is on is not known */
    for (Index = 0; Index < RTL_NUMBER_OF(Unknown); Index++)
    {
        StartFirmware(FirmwareTypeUefi, Unknown[Index].Status, Unknown[Index].Value, Unknown[Index].Length);
        HOST_CHECK(Load(MI_IMAGE_SIGNING_VERIFIED, FALSE) == STATUS_SUCCESS);
        HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, TRUE) == STATUS_INVALID_IMAGE_HASH && TestQueries == 0);
        HOST_CHECK(MmQueryCodeIntegrityOptions() == CODEINTEGRITY_OPTION_ENABLED);
        HOST_CHECK(!TestSharedData.DbgSecureBootEnabled);
    }
    StartFirmware(FirmwareTypeBios, STATUS_NOT_IMPLEMENTED, 0, 0);

    MmInitializeCodeIntegrity(TRUE, TRUE);
    HOST_CHECK(Load(MI_IMAGE_SIGNING_UNVERIFIED, FALSE) == STATUS_SUCCESS && TestQueries == 0);
    HOST_CHECK(MmQueryCodeIntegrityOptions() == CODEINTEGRITY_OPTION_TESTSIGN);

    return HOST_CHECK_DONE();
}
