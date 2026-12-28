/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     An EHCI controller that lost its registers in a sleep is not started again as if it had kept them
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

#include <ntddk.h>

static ULONG ReadRegister(volatile ULONG *Register);
static VOID WriteRegister(volatile ULONG *Register, ULONG Value);
#undef READ_REGISTER_ULONG
#undef WRITE_REGISTER_ULONG
#define READ_REGISTER_ULONG(Register) ReadRegister((volatile ULONG *)(Register))
#define WRITE_REGISTER_ULONG(Register, Value) WriteRegister((volatile ULONG *)(Register), Value)

#include "drivers/usb/usbehci/usbehci.c"
#include <hostcheck.h>

#define FRAME_LIST 0x0109F000
#define ASYNC_LIST 0x010A1000

static EHCI_HW_REGISTERS Registers;
static EHCI_EXTENSION Extension;
static ULONG Starts, Invalidated;

static ULONG ReadRegister(volatile ULONG *Register)
{
    return *Register;
}

/* EHCI 1.0, 2.3.2: the schedules run and the controller halts as the command register says */
static VOID WriteRegister(volatile ULONG *Register, ULONG Value)
{
    if (Register == (volatile ULONG *)&Registers.HcStatus)
        return;
    if (Register == (volatile ULONG *)&Registers.HcCommand && ((EHCI_USB_COMMAND *)&Value)->Run && !Registers.HcCommand.Run)
        Starts++;
    *Register = Value;
    Registers.HcStatus.HCHalted = !Registers.HcCommand.Run;
    Registers.HcStatus.PeriodicStatus = Registers.HcCommand.Run && Registers.HcCommand.PeriodicEnable;
    Registers.HcStatus.AsynchronousStatus = Registers.HcCommand.Run && Registers.HcCommand.AsynchronousEnable;
}

static NTSTATUS NTAPI Wait(PVOID MiniPortExtension, ULONG Milliseconds)
{
    return STATUS_SUCCESS;
}

static ULONG NTAPI InvalidateRootHub(PVOID MiniPortExtension)
{
    Invalidated++;
    return 0;
}

static VOID Sleep(VOID)
{
    EHCI_USB_COMMAND Command = { .AsULONG = 0 };

    RtlZeroMemory(&Registers, sizeof(Registers));
    RtlZeroMemory(&Extension, sizeof(Extension));
    Extension.OperationalRegs = &Registers;
    Extension.PortRoutingControl = EHCI_CONFIG_FLAG_CONFIGURED;
    RegPacket.UsbPortWait = Wait;
    RegPacket.UsbPortInvalidateRootHub = (PVOID)InvalidateRootHub;
    Command.Run = Command.PeriodicEnable = Command.AsynchronousEnable = 1;
    Registers.ConfigFlag = EHCI_CONFIG_FLAG_CONFIGURED;
    Registers.PeriodicListBase = FRAME_LIST;
    Registers.AsyncListBase = ASYNC_LIST;
    WriteRegister((volatile ULONG *)&Registers.HcCommand, Command.AsULONG);
    EHCI_SuspendController(&Extension);
    HOST_CHECK(!Registers.HcCommand.Run && Registers.HcStatus.HCHalted);
    HOST_CHECK(Extension.Flags & EHCI_FLAGS_CONTROLLER_SUSPEND);
    Starts = Invalidated = 0;
}

int main(void)
{
    Sleep();
    HOST_CHECK_MSG(EHCI_ResumeController(&Extension) == MP_STATUS_SUCCESS, "kept: not resumed");
    HOST_CHECK(Starts == 1 && Invalidated == 1 && Registers.HcCommand.PeriodicEnable && Registers.HcCommand.AsynchronousEnable);
    HOST_CHECK(Registers.PeriodicListBase == FRAME_LIST && Registers.AsyncListBase == ASYNC_LIST);
    HOST_CHECK(!(Extension.Flags & EHCI_FLAGS_CONTROLLER_SUSPEND));

    /* EHCI 1.0, 2.3: the registers of the core power well are lost, the configure flag and the ports are kept */
    Sleep();
    RtlZeroMemory(&Registers, FIELD_OFFSET(EHCI_HW_REGISTERS, ConfigFlag));
    HOST_CHECK_MSG(EHCI_ResumeController(&Extension) == MP_STATUS_SUCCESS, "ports kept: not resumed");
    HOST_CHECK(Starts == 1 && Registers.PeriodicListBase == FRAME_LIST && Registers.AsyncListBase == ASYNC_LIST);

    /* EHCI 1.0, 2.3.8: without the configure flag every port belongs to a companion controller */
    Sleep();
    RtlZeroMemory(&Registers, sizeof(Registers));
    HOST_CHECK_MSG(EHCI_ResumeController(&Extension) == MP_STATUS_HW_ERROR, "reset: taken for resumed");
    HOST_CHECK_MSG(Starts == 0 && !Invalidated, "reset: started with configure flag %u", (unsigned)Registers.ConfigFlag);
    return HOST_CHECK_DONE();
}
