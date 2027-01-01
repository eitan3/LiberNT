/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     The port stream that a WaveRT pin hands to its miniport lives as long as the pin, whether or not
 *              the miniport keeps a reference of its own
 * COPYRIGHT:   Copyright 2026 LiberNT
 *
 * NewStream gives the miniport the IPortWaveRTStream of the pin, and a miniport may keep that pointer without
 * AddRef (the port owns it for the pin's lifetime, as it does on Windows); it then allocates its buffer through
 * the port stream at any time until the stream closes. The pin keeps the port stream after Initialize returns
 * and releases it only after the miniport stream is gone.
 */

#include "drivers/audio/portcls/wavert.cpp"
#include "drivers/audio/portcls/pin.cpp"
#include "sdk/lib/drivers/stdunk/stdunk.cpp"
#include <hostrt.h>

static PVOID Freed[8];
static ULONG FreedCount;

/* The port's objects free themselves through ExFreePool; the test keeps what was freed */
extern "C" VOID NTAPI ExFreePool(PVOID Pointer)
{
    if (Pointer == NULL)
        HostFail("ExFreePool(NULL)");
    if (FreedCount < ARRAYSIZE(Freed))
        Freed[FreedCount] = Pointer;
    FreedCount++;
    HostPoolFrees++;
    free(Pointer);
}

static ULONG FreedTimes(PVOID Pointer)
{
    ULONG i, Times = 0;
    for (i = 0; i < FreedCount && i < ARRAYSIZE(Freed); i++)
        if (Freed[i] == Pointer)
            Times++;
    return Times;
}

static BOOLEAN WasFreed(PVOID Pointer)
{
    return FreedTimes(Pointer) != 0;
}

static PMDL AllocatedMdl;
static SIZE_T PagesRequested;
static ULONG PagesFreed;

extern "C" PMDL MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS LowAddress, PHYSICAL_ADDRESS HighAddress, PHYSICAL_ADDRESS SkipBytes,
                                        SIZE_T TotalBytes, MEMORY_CACHING_TYPE CacheType, ULONG Flags)
{
    PMDL Mdl = ExAllocatePoolWithTag(NonPagedPool, sizeof(MDL), ' ldM');

    PagesRequested = TotalBytes;
    if (Mdl)
    {
        Mdl->ByteCount = (ULONG)TotalBytes;
        Mdl->ByteOffset = 0;
        Mdl->StartVa = NULL;
    }
    AllocatedMdl = Mdl;
    return Mdl;
}

extern "C" VOID MmFreePagesFromMdl(PMDL Mdl)
{
    HOST_CHECK(Mdl == AllocatedMdl);
    PagesFreed++;
}

/* A stream of the miniport that keeps the port stream it was given and allocates through it, without AddRef */
class TestStream : public IMiniportWaveRTStream
{
public:
    IPortWaveRTStream *PortStream;
    BOOLEAN PortStreamFreedAtRelease;
    ULONG References;

    TestStream() : PortStream(NULL), PortStreamFreedAtRelease(FALSE), References(0) {}

    STDMETHODIMP QueryInterface(REFIID InterfaceId, PVOID *Interface)
    {
        *Interface = NULL;
        return STATUS_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return ++References; }
    STDMETHODIMP_(ULONG) Release()
    {
        if (--References == 0)
            PortStreamFreedAtRelease = WasFreed(PortStream);
        return References;
    }
    STDMETHODIMP SetFormat(PKSDATAFORMAT DataFormat) { return STATUS_SUCCESS; }
    STDMETHODIMP SetState(KSSTATE State) { return STATUS_SUCCESS; }
    STDMETHODIMP GetPosition(PKSAUDIO_POSITION Position) { Position->PlayOffset = Position->WriteOffset = 0; return STATUS_SUCCESS; }
    STDMETHODIMP AllocateAudioBuffer(ULONG RequestedSize, PMDL *AudioBufferMdl, ULONG *ActualSize, ULONG *OffsetFromFirstPage, MEMORY_CACHING_TYPE *CacheType)
    {
        PHYSICAL_ADDRESS High;
        High.QuadPart = -1;
        *AudioBufferMdl = PortStream->AllocatePagesForMdl(High, RequestedSize);
        *ActualSize = RequestedSize;
        *OffsetFromFirstPage = 0;
        *CacheType = MmCached;
        return *AudioBufferMdl ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
    }
    STDMETHODIMP_(VOID) FreeAudioBuffer(PMDL AudioBufferMdl, ULONG BufferSize) { PortStream->FreePagesFromMdl(AudioBufferMdl); }
    STDMETHODIMP_(VOID) GetHWLatency(KSRTAUDIO_HWLATENCY *hwLatency) { RtlZeroMemory(hwLatency, sizeof(*hwLatency)); }
    STDMETHODIMP GetPositionRegister(KSRTAUDIO_HWREGISTER *Register) { return STATUS_NOT_SUPPORTED; }
    STDMETHODIMP GetClockRegister(KSRTAUDIO_HWREGISTER *Register) { return STATUS_NOT_SUPPORTED; }
};

class TestMiniport : public IMiniportWaveRT
{
public:
    TestStream *Stream;

    TestMiniport(TestStream *TheStream) : Stream(TheStream) {}

    STDMETHODIMP QueryInterface(REFIID InterfaceId, PVOID *Interface) { *Interface = NULL; return STATUS_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() { return 1; }
    STDMETHODIMP_(ULONG) Release() { return 1; }
    STDMETHODIMP GetDescription(PPCFILTER_DESCRIPTOR *Description) { *Description = NULL; return STATUS_NOT_SUPPORTED; }
    STDMETHODIMP DataRangeIntersection(ULONG PinId, PKSDATARANGE DataRange, PKSDATARANGE MatchingDataRange, ULONG OutputBufferLength,
                                       PVOID Data, PULONG DataSize) { return STATUS_NOT_IMPLEMENTED; }
    STDMETHODIMP_(VOID) PowerChange(POWER_STATE NewState) {}
    STDMETHODIMP Init(PUNKNOWN UnknownAdapter, PRESOURCELIST ResourceList, PPORTWAVERT Port) { return STATUS_SUCCESS; }
    STDMETHODIMP NewStream(PMINIPORTWAVERTSTREAM *StreamOut, PPORTWAVERTSTREAM PortStream, ULONG Pin, BOOLEAN Capture, PKSDATAFORMAT DataFormat)
    {
        HOST_CHECK(PortStream != NULL);
        Stream->PortStream = PortStream;
        Stream->AddRef();
        *StreamOut = Stream;
        return STATUS_SUCCESS;
    }
    STDMETHODIMP GetDeviceDescription(PDEVICE_DESCRIPTION DeviceDescription) { return STATUS_NOT_SUPPORTED; }
};

static void Run(BOOLEAN Capture)
{
    TestStream Stream;
    TestMiniport Miniport(&Stream);
    CPinWaveRT *Pin;
    PHYSICAL_ADDRESS High;
    ULONG FreedBefore;
    NTSTATUS Status;

    Pin = new(NonPagedPoolNx, PCP_TAG) CPinWaveRT(0, Capture);
    HOST_CHECK(Pin != NULL);
    FreedCount = 0;
    Status = Pin->Initialize(&Miniport, NULL);
    HOST_CHECK(Status == STATUS_SUCCESS);
    FreedBefore = FreedCount;
    HOST_CHECK_MSG(FreedBefore == 0, "%s stream: the port stream is freed %u times while the pin lives", Capture ? "capture" : "render", FreedBefore);

    if (FreedBefore == 0)
    {
        /* The miniport allocates its buffer through the port stream after Initialize returned */
        High.QuadPart = -1;
        PagesFreed = 0;
        HOST_CHECK(Stream.PortStream->AllocatePagesForMdl(High, 4096) == AllocatedMdl && PagesRequested == 4096);
        HOST_CHECK(Stream.PortStream->GetPhysicalPagesCount(AllocatedMdl) == 1);
        Stream.PortStream->FreePagesFromMdl(AllocatedMdl);
        HOST_CHECK(PagesFreed == 1);
        FreedCount = 0;
    }

    /* The miniport stream goes first, the port stream follows; the pin itself is another object */
    delete Pin;
    HOST_CHECK_MSG(FreedTimes(Stream.PortStream) == 1,
                   "%s stream: the port stream is freed %u times at the pin's end", Capture ? "capture" : "render", FreedTimes(Stream.PortStream));
    HOST_CHECK(Stream.References == 0);
    HOST_CHECK_MSG(!Stream.PortStreamFreedAtRelease, "%s stream: the port stream went before the miniport stream", Capture ? "capture" : "render");
}

int main()
{
    Run(FALSE);
    Run(TRUE);
    return HOST_CHECK_DONE();
}
