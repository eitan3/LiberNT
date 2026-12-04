/*
 * PROJECT:         ReactOS HDAudio Driver
 * LICENSE:         GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:         Topology miniport
 * COPYRIGHT:       Copyright 2025-2026 Oleg Dubinskiy <oleg.dubinskiy@reactos.org>
 */

#include "private.h"

#define NDEBUG
#include <debug.h>

NTSTATUS
NTAPI
CMiniportTopology::QueryInterface(IN REFIID refiid, OUT PVOID *Output)
{
    UNICODE_STRING GuidString;

    if (IsEqualGUIDAligned(refiid, IID_IMiniport) ||
        IsEqualGUIDAligned(refiid, IID_IUnknown) ||
        IsEqualGUIDAligned(refiid, IID_IMiniportTopology))
    {
        *Output = PVOID(PMINIPORTTOPOLOGY(this));
        PUNKNOWN(*Output)->AddRef();
        return STATUS_SUCCESS;
    }

    if (RtlStringFromGUID(refiid, &GuidString) == STATUS_SUCCESS)
    {
        DPRINT("CMiniportTopology::QueryInterface no interface!!! iface %S\n", GuidString.Buffer);
        RtlFreeUnicodeString(&GuidString);
    }
    return STATUS_UNSUCCESSFUL;
}

NTSTATUS
NTAPI
CMiniportTopology::GetDescription(OUT PPCFILTER_DESCRIPTOR* Description)
{
    *Description = m_FilterDescription;
    return STATUS_SUCCESS;
}

NTSTATUS
NTAPI
CMiniportTopology::DataRangeIntersection(
    IN ULONG PinId,
    IN PKSDATARANGE DataRange,
    IN PKSDATARANGE MatchingDataRange,
    IN ULONG OutputBufferLength,
    OUT PVOID ResultantFormat OPTIONAL,
    OUT PULONG ResultantFormatLength)
{
    UNIMPLEMENTED_ONCE;
    return STATUS_NOT_IMPLEMENTED;
}

NTSTATUS
NTAPI
CMiniportTopology::Init(
    IN PUNKNOWN UnknownAdapter,
    IN PRESOURCELIST ResourceList,
    IN PPORTTOPOLOGY Port)
{
    NTSTATUS Status;

    m_Port = Port;
    m_Port->AddRef();
    /* the amplifiers of the volume and mute are found once, then the saved levels go into them (R1-11, R1-12) */
    HDAUDIO_InitAmplifiers(this);
    HDAUDIO_RestoreMasterSettings(this);

    ASSERT(m_PortEvents == NULL);
    Status = m_Port->QueryInterface(IID_IPortEvents, (PVOID*)&m_PortEvents);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("HDAUDIO: the topology port has no IPortEvents, status %x\n", Status);
        m_PortEvents = NULL;
        return STATUS_SUCCESS;
    }

    Status = m_Adapter->RegisterJackTopology(this);
    if (!NT_SUCCESS(Status))
    {
        DPRINT1("HDAUDIO: RegisterJackTopology failed with %x\n", Status);
        m_PortEvents->Release();
        m_PortEvents = NULL;
    }
    return STATUS_SUCCESS;
}

CMiniportTopology::~CMiniportTopology()
{
    HdaFreeAmpSet(&mAmps);
    if (m_PortEvents)
    {
        m_Adapter->UnregisterJackTopology(this);
        m_PortEvents->Release();
        m_PortEvents = NULL;
    }
    m_Adapter->Release();
}

BOOLEAN
CMiniportTopology::HasPinNode(IN ULONG PinNodeId)
{
    ASSERT(m_PinCount <= RTL_NUMBER_OF(m_PinIds));

    for (ULONG Index = 0; Index < m_PinCount; Index++)
    {
        if (m_PinIds[Index] == PinNodeId)
            return TRUE;
    }
    return FALSE;
}

VOID
CMiniportTopology::GenerateJackEvent()
{
    ASSERT(KeGetCurrentIrql() <= DISPATCH_LEVEL);
    ASSERT(m_PortEvents != NULL);

    m_PortEvents->GenerateEventList(const_cast<GUID *>(&KSEVENTSETID_PinCapsChange), KSEVENT_PINCAPS_JACKINFOCHANGE, TRUE,
                                    HDAUDIO_TOPOLOGY_JACK_PIN, FALSE, MAXULONG);
}

NTSTATUS
CMiniportTopology::AddJackEvent(IN PKSEVENT_ENTRY EventEntry)
{
    ASSERT(EventEntry != NULL);

    if (!m_PortEvents)
        return STATUS_NOT_SUPPORTED;

    m_PortEvents->AddEventToEventList(EventEntry);
    return STATUS_SUCCESS;
}

NTSTATUS
HDAUDIO_NewMiniportTopology(
    OUT PMINIPORTTOPOLOGY* OutMiniport,
    IN ULONG AssociatedPinsCount,
    IN PULONG AssociatedPinIds,
    IN CFunctionGroupNode * Node,
    IN CAdapterCommon * Adapter,
    IN PPCFILTER_DESCRIPTOR FilterDescription,
    IN BOOLEAN Capture)
{
    CMiniportTopology *This;

    This = new (NonPagedPool, TAG_HDAUDIO) CMiniportTopology(NULL, AssociatedPinsCount, AssociatedPinIds, Node, Adapter, FilterDescription, Capture);
    if (!This)
    {
        // out of memory
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    // add reference
    This->AddRef();

    // return result
    *OutMiniport = This;

    // done
    return STATUS_SUCCESS;
}
