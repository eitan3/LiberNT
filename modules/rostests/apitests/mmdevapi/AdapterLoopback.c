/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     A virtual audio cable carries what an application plays into its input to its output
 * COPYRIGHT:   Copyright 2026 LiberNT
 *
 * A cable whose endpoints belong to an adapter with CableAdapterName in its name loops the render stream
 * back into the capture stream. The test plays a tone into the render endpoint and records from the capture
 * endpoint at the same time, and expects the recorded samples to carry the tone. Without such an adapter the
 * test is skipped, so it needs the vendor's driver installed in the guest.
 */

#include <apitest.h>

#define COBJMACROS
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#include <math.h>

#define CableAdapterName L"VB-Audio"
#define ToneFrequency 440.0
#define ToneAmplitude 0.5
#define TestDurationMs 4000
#define MinimumPeak 0.25

static const PROPERTYKEY AdapterName = { { 0xb3f8fa53, 0x0004, 0x438e, { 0x90, 0x03, 0x51, 0xa4, 0x6e, 0x13, 0x9b, 0xfc } }, 6 };

static BOOL IsFloat(const WAVEFORMATEX *Format)
{
    const WAVEFORMATEXTENSIBLE *Extensible = (const WAVEFORMATEXTENSIBLE *)Format;

    return Format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
           (Format->wFormatTag == WAVE_FORMAT_EXTENSIBLE && IsEqualGUID(&Extensible->SubFormat, &KSDATAFORMAT_SUBTYPE_IEEE_FLOAT));
}

/* Writes the next samples of the tone into the buffer of the render endpoint */
static VOID WriteTone(PBYTE Data, UINT32 Frames, const WAVEFORMATEX *Format, PULONG64 Sample)
{
    FLOAT Float;
    INT16 Int16;
    INT32 Int32;
    UINT32 i, c;

    for (i = 0; i < Frames; i++)
    {
        double Value = ToneAmplitude * sin(2.0 * 3.141592653589793 * ToneFrequency * (*Sample)++ / Format->nSamplesPerSec);
        for (c = 0; c < Format->nChannels; c++)
        {
            if (IsFloat(Format))
            {
                Float = (FLOAT)Value;
                memcpy(Data, &Float, sizeof(Float));
                Data += sizeof(Float);
            }
            else if (Format->wBitsPerSample == 16)
            {
                Int16 = (INT16)(Value * 32767.0);
                memcpy(Data, &Int16, sizeof(Int16));
                Data += sizeof(Int16);
            }
            else
            {
                Int32 = (INT32)(Value * 2147483647.0);
                memcpy(Data, &Int32, sizeof(Int32));
                Data += sizeof(Int32);
            }
        }
    }
}

/* Reads the amplitude of the recorded samples, relative to the full scale */
static VOID ReadAmplitude(const BYTE *Data, UINT32 Frames, const WAVEFORMATEX *Format, double *Peak, double *Sum)
{
    DOUBLE Value;
    UINT32 i, c, Count = Frames * Format->nChannels;

    for (i = 0; i < Count; i++)
    {
        if (IsFloat(Format))
        {
            FLOAT Sample;
            memcpy(&Sample, Data, sizeof(Sample));
            Data += sizeof(Sample);
            Value = Sample;
        }
        else if (Format->wBitsPerSample == 16)
        {
            INT16 Sample;
            memcpy(&Sample, Data, sizeof(Sample));
            Data += sizeof(Sample);
            Value = Sample / 32768.0;
        }
        else
        {
            INT32 Sample;
            memcpy(&Sample, Data, sizeof(Sample));
            Data += sizeof(Sample);
            Value = Sample / 2147483648.0;
        }
        Value = fabs(Value);
        if (Value > *Peak)
            *Peak = Value;
        *Sum += Value * Value;
        (void)c;
    }
}

static IMMDevice *FindDevice(IMMDeviceEnumerator *Enumerator, EDataFlow Flow)
{
    IMMDeviceCollection *Collection;
    IMMDevice *Device, *Found = NULL;
    IPropertyStore *Store;
    PROPVARIANT Value;
    UINT Count = 0, i;

    if (FAILED(IMMDeviceEnumerator_EnumAudioEndpoints(Enumerator, Flow, DEVICE_STATE_ACTIVE, &Collection)))
        return NULL;
    IMMDeviceCollection_GetCount(Collection, &Count);
    for (i = 0; i < Count && !Found; i++)
    {
        if (FAILED(IMMDeviceCollection_Item(Collection, i, &Device)))
            continue;
        if (SUCCEEDED(IMMDevice_OpenPropertyStore(Device, STGM_READ, &Store)))
        {
            PropVariantInit(&Value);
            if (SUCCEEDED(IPropertyStore_GetValue(Store, &AdapterName, &Value)) && Value.vt == VT_LPWSTR &&
                wcsstr(Value.pwszVal, CableAdapterName))
                Found = Device;
            PropVariantClear(&Value);
            IPropertyStore_Release(Store);
        }
        if (!Found)
            IMMDevice_Release(Device);
    }
    IMMDeviceCollection_Release(Collection);
    return Found;
}

static IAudioClient *OpenClient(IMMDevice *Device, WAVEFORMATEX **Format)
{
    IAudioClient *Client;

    if (FAILED(IMMDevice_Activate(Device, &IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&Client)))
        return NULL;
    if (FAILED(IAudioClient_GetMixFormat(Client, Format)) ||
        FAILED(IAudioClient_Initialize(Client, AUDCLNT_SHAREMODE_SHARED, 0, 2000000, 0, *Format, NULL)))
    {
        IAudioClient_Release(Client);
        return NULL;
    }
    return Client;
}

START_TEST(AdapterLoopback)
{
    IMMDeviceEnumerator *Enumerator = NULL;
    IMMDevice *RenderDevice, *CaptureDevice;
    IAudioClient *RenderClient, *CaptureClient;
    IAudioRenderClient *Render;
    IAudioCaptureClient *Capture;
    WAVEFORMATEX *RenderFormat = NULL, *CaptureFormat = NULL;
    BYTE *Data;
    UINT32 Frames, Padding, Packet, BufferSize, CapturedFrames = 0;
    DWORD Flags;
    ULONGLONG Sample = 0, Total = 0;
    double Peak = 0, Sum = 0;
    ULONGLONG Start;
    HRESULT hr;

    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED)))
        return;
    hr = CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER, &IID_IMMDeviceEnumerator, (void **)&Enumerator);
    ok(SUCCEEDED(hr), "CoCreateInstance failed: 0x%lx\n", hr);
    if (FAILED(hr))
        return;

    RenderDevice = FindDevice(Enumerator, eRender);
    CaptureDevice = FindDevice(Enumerator, eCapture);
    if (!RenderDevice || !CaptureDevice)
    {
        skip("no adapter with \"%ls\" in its name has active render and capture endpoints\n", CableAdapterName);
        IMMDeviceEnumerator_Release(Enumerator);
        return;
    }

    RenderClient = OpenClient(RenderDevice, &RenderFormat);
    CaptureClient = OpenClient(CaptureDevice, &CaptureFormat);
    ok(RenderClient && CaptureClient, "opening the cable's streams failed\n");
    if (!RenderClient || !CaptureClient)
        return;
    ok(IAudioClient_GetService(RenderClient, &IID_IAudioRenderClient, (void **)&Render) == S_OK, "no render service\n");
    ok(IAudioClient_GetService(CaptureClient, &IID_IAudioCaptureClient, (void **)&Capture) == S_OK, "no capture service\n");

    IAudioClient_GetBufferSize(RenderClient, &BufferSize);
    if (SUCCEEDED(IAudioRenderClient_GetBuffer(Render, BufferSize, &Data)))
    {
        WriteTone(Data, BufferSize, RenderFormat, &Sample);
        IAudioRenderClient_ReleaseBuffer(Render, BufferSize, 0);
    }
    ok(IAudioClient_Start(RenderClient) == S_OK, "the render stream did not start\n");
    ok(IAudioClient_Start(CaptureClient) == S_OK, "the capture stream did not start\n");

    Start = GetTickCount64();
    while (GetTickCount64() - Start < TestDurationMs)
    {
        if (SUCCEEDED(IAudioClient_GetCurrentPadding(RenderClient, &Padding)) && Padding < BufferSize)
        {
            Frames = BufferSize - Padding;
            if (SUCCEEDED(IAudioRenderClient_GetBuffer(Render, Frames, &Data)))
            {
                WriteTone(Data, Frames, RenderFormat, &Sample);
                IAudioRenderClient_ReleaseBuffer(Render, Frames, 0);
            }
        }
        Packet = 0;
        while (SUCCEEDED(IAudioCaptureClient_GetNextPacketSize(Capture, &Packet)) && Packet)
        {
            if (FAILED(IAudioCaptureClient_GetBuffer(Capture, &Data, &Frames, &Flags, NULL, NULL)))
                break;
            if (!(Flags & AUDCLNT_BUFFERFLAGS_SILENT))
            {
                ReadAmplitude(Data, Frames, CaptureFormat, &Peak, &Sum);
                CapturedFrames += Frames;
                Total += Frames;
            }
            IAudioCaptureClient_ReleaseBuffer(Capture, Frames);
        }
        Sleep(10);
    }
    IAudioClient_Stop(RenderClient);
    IAudioClient_Stop(CaptureClient);

    trace("captured %u non-silent frames, peak %.3f, rms %.3f\n", CapturedFrames, Peak, Total ? sqrt(Sum / Total) : 0.0);
    ok(CapturedFrames > CaptureFormat->nSamplesPerSec * TestDurationMs / 1000 / 4,
       "the cable carried %u frames of audio\n", CapturedFrames);
    ok(Peak > MinimumPeak, "the recorded samples peak at %.3f, below %.3f\n", Peak, (double)MinimumPeak);
}
