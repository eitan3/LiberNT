#!/usr/bin/env python3
# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     The loader draws on the GOP of the firmware's console output device
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--root', required=True)
parser.add_argument('--cc', required=True)
args = parser.parse_args()
root = pathlib.Path(args.root)
source = (root / 'bootloader/uefi/platform.c').read_text()

match = re.search(r'(?ms)^EFI_GRAPHICS_OUTPUT_PROTOCOL\*\nFwGetConsoleGop\(VOID\)\n\{.*?^\}\n', source)
if not match:
    print('FAIL: bootloader/uefi/platform.c has no FwGetConsoleGop; the loader takes the first GOP the firmware registered')
    sys.exit(1)

for caller, pattern in (('bootloader/uefi/platform.c', r'(?ms)^FwGetFrameBuffer\(.*?^\}\n'),
                        ('bootloader/uefi/console.c', r'(?ms)^FwGetGop\(VOID\)\n\{.*?^\}\n')):
    body = re.search(pattern, (root / caller).read_text())
    if not body or 'FwGetConsoleGop()' not in body.group(0) or 'LocateProtocol' in body.group(0):
        print(f'FAIL: {caller} does not take its GOP from FwGetConsoleGop')
        sys.exit(1)

fixture = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int UINT32;
typedef size_t UINTN;
typedef intptr_t INTN;
typedef UINTN EFI_STATUS;
typedef void* EFI_HANDLE;
#define VOID void
#define EFIAPI
#define EFI_SUCCESS 0
#define EFI_NOT_FOUND (((UINTN)1 << (sizeof(UINTN) * 8 - 1)) | 14)
#define EFI_ERROR(Status) ((INTN)(Status) < 0)
typedef struct { UINT32 Data1; unsigned short Data2, Data3; unsigned char Data4[8]; } EFI_GUID;
typedef struct { unsigned char Type, SubType, Length[2]; } EFI_DEVICE_PATH_PROTOCOL;
typedef struct { UINT32 HorizontalResolution; } EFI_GRAPHICS_OUTPUT_MODE_INFORMATION;
typedef struct { EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* Info; } EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE;
typedef struct { EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE* Mode; } EFI_GRAPHICS_OUTPUT_PROTOCOL;
typedef struct
{
    EFI_STATUS (EFIAPI* HandleProtocol)(EFI_HANDLE, EFI_GUID*, VOID**);
    EFI_STATUS (EFIAPI* LocateProtocol)(EFI_GUID*, VOID*, VOID**);
} EFI_BOOT_SERVICES;
typedef struct { EFI_HANDLE ConsoleOutHandle; EFI_BOOT_SERVICES* BootServices; } EFI_SYSTEM_TABLE;
static EFI_SYSTEM_TABLE* GlobalSystemTable;
static EFI_GUID FwGraphicsOutputGuid = { 1 };
static EFI_GUID FwDevicePathGuid = { 2 };
'''

harness = r'''
typedef struct
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL* Gop;
    EFI_DEVICE_PATH_PROTOCOL* Path;
} FAKE_HANDLE;

static EFI_GRAPHICS_OUTPUT_PROTOCOL* FirstGop;
static EFI_DEVICE_PATH_PROTOCOL GpuPath[1];

static EFI_STATUS EFIAPI FakeHandleProtocol(EFI_HANDLE Handle, EFI_GUID* Guid, VOID** Interface)
{
    FAKE_HANDLE* Fake = Handle;

    if (Guid == &FwGraphicsOutputGuid && Fake->Gop)
    {
        *Interface = Fake->Gop;
        return EFI_SUCCESS;
    }
    if (Guid == &FwDevicePathGuid && Fake->Path)
    {
        *Interface = Fake->Path;
        return EFI_SUCCESS;
    }
    return EFI_NOT_FOUND;
}

static EFI_STATUS EFIAPI FakeLocateProtocol(EFI_GUID* Guid, VOID* Registration, VOID** Interface)
{
    (void)Registration;
    if (Guid != &FwGraphicsOutputGuid)
        abort();
    if (!FirstGop)
        return EFI_NOT_FOUND;
    *Interface = FirstGop;
    return EFI_SUCCESS;
}

static int Failures;

static void Expect(const char* Case, EFI_GRAPHICS_OUTPUT_PROTOCOL* Expected)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL* Gop = FwGetConsoleGop();

    if (Gop != Expected)
    {
        printf("FAIL %s: got %p, expected %p\n", Case, (void*)Gop, (void*)Expected);
        Failures++;
    }
}

int main(void)
{
    EFI_BOOT_SERVICES BootServices = { FakeHandleProtocol, FakeLocateProtocol };
    EFI_SYSTEM_TABLE SystemTable = { NULL, &BootServices };
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION Info = { 1920 };
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE Mode = { &Info };
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE NoInfo = { NULL };
    EFI_GRAPHICS_OUTPUT_PROTOCOL IntelGop = { &Mode }, NvidiaGop = { &Mode }, SplitterGop = { &Mode }, Unready = { &NoInfo };
    FAKE_HANDLE Nvidia = { &NvidiaGop, GpuPath };
    FAKE_HANDLE Splitter = { &SplitterGop, NULL };
    FAKE_HANDLE SerialOnly = { NULL, GpuPath };
    FAKE_HANDLE UnreadyGpu = { &Unready, GpuPath };

    GlobalSystemTable = &SystemTable;

    /* Meteor Lake mini PC: the iGPU's GOP was registered first, the firmware console is the OCuLink GPU. */
    FirstGop = &IntelGop;
    SystemTable.ConsoleOutHandle = &Nvidia;
    Expect("console on a GPU registered after the first GOP", &NvidiaGop);

    SystemTable.ConsoleOutHandle = &Splitter;
    Expect("console split over several devices", &IntelGop);

    SystemTable.ConsoleOutHandle = &SerialOnly;
    Expect("console device without a GOP", &IntelGop);

    SystemTable.ConsoleOutHandle = &UnreadyGpu;
    Expect("console GOP without a mode", &IntelGop);

    SystemTable.ConsoleOutHandle = NULL;
    Expect("no console output handle", &IntelGop);

    FirstGop = &Unready;
    Expect("first GOP without a mode", NULL);

    FirstGop = NULL;
    Expect("no GOP at all", NULL);

    FirstGop = &IntelGop;
    SystemTable.ConsoleOutHandle = &Nvidia;
    Nvidia.Gop = &IntelGop;
    Expect("console is the first GOP", &IntelGop);

    printf("%s: %d failure(s)\n", Failures ? "FAIL" : "PASS", Failures);
    return Failures != 0;
}
'''

with tempfile.TemporaryDirectory() as work:
    program = pathlib.Path(work) / 'gop-console'
    unit = pathlib.Path(work) / 'gop-console.c'
    unit.write_text(fixture + match.group(0) + harness)
    subprocess.run([args.cc, '-std=c11', '-Wall', '-Werror', '-g', '-O1', '-fsanitize=address,undefined',
                    '-fno-omit-frame-pointer', str(unit), '-o', str(program)], check=True)
    sys.exit(subprocess.run([str(program)]).returncode)
