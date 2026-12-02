/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     Driver definitions for the Intel Wi-Fi 7 BE200 PCIe adapter
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

#include <ntddk.h>
#include <ndis.h>
#include <windot11.h>
#include <nwifi_sae.h>

#include "iwlhw.h"
#include "iwlfw.h"
#include "iwldisc.h"
#include "iwlwait.h"
#include "iwlcap.h"
#include "iwlerr.h"
#include "iwllink.h"
#include "iwlrxmpdu.h"
#include "iwlsec.h"
#include "iwlrst.h"

#define IWL_TAG                         'lwIB'

#define IWL_FIRMWARE_PATH               L"\\SystemRoot\\System32\\drivers\\intel\\iwlwifi-gl-c0-fm-c0-c109.ucode"
#define IWL_FIRMWARE_MAX_SIZE           (8 * 1024 * 1024)

#define IWL_ADDRESS_LENGTH              6
#define IWL_MTU_SIZE                    1500
#define IWL_MAX_80211_FRAME             2346
#define IWL_MAX_BSS                     48
#define IWL_MAX_IE_BYTES                768
#define IWL_HELD_RX_MAX                 8
#define IWL_TX_QUEUE_DEPTH              32
#define IWL_RX_QUEUE_DEPTH              IWL_RX_POSTED
#define IWL_RX_BUFFER_SIZE              IWL_RB_SIZE
#define IWL_LINK_SPEED_BPS              54000000ULL
#define IWL_SCAN_DWELL_MS               120
#define IWL_SCAN_TIMEOUT_MS             10000
#define IWL_AUTH_TIMEOUT_MS             300
#define IWL_ASSOC_TIMEOUT_MS            300
#define IWL_MLME_RETRIES                3
#define IWL_ASSOC_COMEBACK_MAX          8
#define IWL_JOIN_ATTEMPTS               2
#define IWL_SA_QUERY_MAX_TIMEOUT_MS     1024
#define IWL_SAE_TIMEOUT_MS              500
#define IWL_SAE_PARAMS_TIMEOUT_MS       3000
#define IWL_SAE_ROUNDS                  8
#define IWL_BEACON_LOSS_MS              8000
/* the link's counters, one line every this long while associated (mlme.c IwlCheckLink) */
#define IWL_LINK_COUNTERS_PERIOD_MS     10000
/* the worker's steps through a pass (Adapter->WorkerPhase, iwlbe.h IwlWorkerPhase), for the
 * watchdog's stall line and the worker's own slow-pass line: the receive freeze of WIFI-20's second
 * image showed a used ring the worker did not read for nine seconds and nothing of where it stood */
#define IWL_WORKER_WAITING              0   /* the wait for the event or the poll */
#define IWL_WORKER_PASS_BEGIN           1   /* the gate taken, the causes read */
#define IWL_WORKER_SERVICE              2   /* IwlServiceRx between frames */
#define IWL_WORKER_DISPATCH             3   /* IwlDispatchPacket, a frame's handler */
#define IWL_WORKER_INDICATE             4   /* NdisMIndicateReceiveNetBufferLists */
#define IWL_WORKER_RESTACK              5   /* IwlRestockRx */
#define IWL_WORKER_REARM                6   /* the interrupts re-armed */
#define IWL_WORKER_PUMP                 7   /* IwlTxPump, an NBL taken */
#define IWL_WORKER_SEND                 8   /* IwlSendNetBuffer, IwlTxFrame */
#define IWL_WORKER_COMPLETE             9   /* NdisMSendNetBufferListsComplete */
#define IWL_WORKER_PHASE_COUNT          10
/* the watchdog prints the ring's unread frames once they have stayed unread this long, again every
 * IWL_RX_STALL_PRINT_MS; a pass longer than IWL_SLOW_PASS_MS prints its own line at its end */
#define IWL_RX_STALL_MS                 2000
#define IWL_RX_STALL_PRINT_MS           10000
#define IWL_SLOW_PASS_MS                500
/* the restart waits this long for the worker's pass through the device to end before it stops the
 * device (mlme.c IwlRestartFirmware) */
#define IWL_WORKER_HOLD_MAX_MS          200

/* A held DISCONNECT_REQUEST completes with a failure when no disassociation indication
 * came within this time (the command thread ticks once a second). */
#define IWL_DISCONNECT_WATCHDOG_MS     2000
/* the deauthentication queued at a leave waits this long for the firmware to take it before the
 * station's teardown flushes the management queue (mlme.c IwlWaitQueueDrain) */
#define IWL_DEAUTH_WAIT_MS             50
#define IWL_SESSION_DURATION_TU         900

#define IWL_CMD_TIMEOUT_MS              2000
/* a station's queues are waited for, after their flush, until the transmit responses made them empty
 * (mac.c IwlFlushStation); the bound is the driver's own, the reference's wait of the same purpose
 * is pcie/trans.c:2608-2668 iwl_trans_pcie_wait_txq_empty */
#define IWL_FLUSH_WAIT_MS               200
#define IWL_ALIVE_TIMEOUT_MS            5000
#define IWL_INIT_TIMEOUT_MS             2000
#define IWL_LOAD_TRACE_MAX              8
#define IWL_RX_TRACE_MAX                3
/* The frames a load dispatches (IwlServiceRx, IwlLogRxFrame): the first IWL_RX_FRAME_LINES with
 * their used entry and the first IWL_RX_FRAME_BYTES of the buffer, every frame up to
 * IWL_RX_FRAME_COMPACT_LINES with one compact line of its header words alone, nothing after; and the
 * alive wait's samples of the receive engine's status register after the restock (IwlLogRxSample),
 * one line whenever it changes.  The first frame (the ALIVE notification) prints its bytes through
 * the umac version, sku_id, imr and platform_id (the reference's fw/api/alive.h), then the rest of
 * the frame in continuation lines of the same width up to its length (IwlLogRxFrame) */
#define IWL_RX_FRAME_LINES              3
#define IWL_RX_FRAME_COMPACT_LINES      24
#define IWL_RX_FRAME_BYTES              48
#define IWL_RX_RFH_LINES                6
/* The alive wait's comparison of the normal mapping against the non-cached alias (IwlMapRxAlias):
 * one line at the first sample with a closed count and at the two after it, the first entries of
 * the used ring in each */
#define IWL_RX_ALIAS_LINES              3
#define IWL_RX_ALIAS_ENTRIES            4
/* The alive wait samples the receive status word every millisecond by stalling for this long after
 * the kick: the clock's tick is coarser (the worker's 10 ms waits land on a 15.6 ms grid on the
 * device), so a timed wait cannot sample faster */
#define IWL_RX_SAMPLE_MS                300
#define IWL_RESTOCK_TRACE_MAX           2
/* Interrupts whose cause came from the table alone, one line each in the service routine (IwlIsr) */
#define IWL_ICT_TRACE_MAX               8
/* The MSI-X vectors the first-interrupt record keeps (IwlIsr, IwlLogMsixFirst): the bus routes
 * one message, the record has room for a few more */
#define IWL_MSIX_VECTORS_MAX            4
/* The alive wait writes the receive ring's pointer a second time this many milliseconds after the
 * first write went out (IwlLogRxSample), the same word */
#define IWL_RX_WRPTR_AGAIN_MS           2
#define IWL_NOTIF_MAX                   256
#define IWL_CMD_BUFFERS                 2
#define IWL_CMD_BUFFER_SIZE             4096
#define IWL_RESP_MAX                    2048

/* The receive ring as the reference sizes it for this family: iwl_trans_get_num_rbds doubles the
 * radio configuration's count for AX210 and later (iwl-trans.h:1164-1174), IWL_NUM_RBDS_EHT is
 * 4096 (iwl-config.h:382, cfg/rf-fm.c:22), so the queue holds 8192 descriptors (pcie/rx.c:726)
 * and the context's mcr_size is 13. The buffers posted at a time are the driver's own count */
#define IWL_RX_RING_SIZE                8192
#define IWL_RX_POSTED                   504
#define IWL_RB_PER_CHUNK                16
#define IWL_RB_CHUNKS                   ((IWL_RX_POSTED + IWL_RB_PER_CHUNK - 1) / IWL_RB_PER_CHUNK)

#define IWL_TXQ_SIZE                    128
#define IWL_TXQ_BUFFERS                 32
#define IWL_TXQ_BUFFER_SIZE             2560
#define IWL_STA_ID_AP                   0
#define IWL_MAC_ID                      0
#define IWL_LINK_FW_ID                  0
#define IWL_PHY_ID                      0

#define DOT11_FC0_SUBTYPE_MASK          0xf0
#define DOT11_SUBTYPE_ASSOC_REQ         0x00
#define DOT11_SUBTYPE_ASSOC_RESP        0x10
#define DOT11_SUBTYPE_PROBE_REQ         0x40
#define DOT11_SUBTYPE_PROBE_RESP        0x50
#define DOT11_SUBTYPE_BEACON            0x80
#define DOT11_SUBTYPE_DISASSOC          0xa0
#define DOT11_SUBTYPE_AUTH              0xb0
#define DOT11_SUBTYPE_DEAUTH            0xc0
#define DOT11_SUBTYPE_ACTION            0xd0
#define DOT11_FC1_TODS                  0x01
#define DOT11_FC1_FROMDS                0x02
#define DOT11_HEADER_LENGTH             24
#define DOT11_QOS_SUBTYPE               0x80
#define DOT11_FCS_LENGTH                4

#define DOT11_IE_SSID                   0
#define DOT11_IE_RATES                  1
#define DOT11_IE_DS_PARAMS              3
#define DOT11_IE_TIM                    5
#define DOT11_IE_RSN                    48
#define DOT11_IE_TIMEOUT_INTERVAL       56
#define DOT11_IE_EXT_RATES              50
#define DOT11_IE_VENDOR                 221
#define IWL_RATE_MASK_CCK               0x00F
#define IWL_RATE_MASK_OFDM              0xFF0

typedef struct _IWL_DMA
{
    PVOID Va;
    NDIS_PHYSICAL_ADDRESS Pa;
    ULONG Length;
    BOOLEAN Cached;
} IWL_DMA, *PIWL_DMA;

typedef struct _IWL_TXQ
{
    IWL_DMA Tfds;
    IWL_DMA ByteCounts;
    IWL_DMA Buffers;
    USHORT Id;
    USHORT Size;
    USHORT Write;
    USHORT Read;
    BOOLEAN Ready;
} IWL_TXQ, *PIWL_TXQ;

typedef struct _IWL_BSS
{
    UCHAR Bssid[IWL_ADDRESS_LENGTH];
    UCHAR Ssid[DOT11_SSID_MAX_LENGTH];
    ULONG SsidLength;
    ULONG Channel;
    LONG Rssi;
    USHORT Capability;
    USHORT BeaconPeriod;
    UCHAR DtimPeriod;          /* beacon intervals per DTIM (the TIM element), 1 when the beacon
                                * carries none */
    ULONGLONG Timestamp;
    ULONGLONG LastSeen;
    ULONG IeLength;
    UCHAR Ies[IWL_MAX_IE_BYTES];
} IWL_BSS, *PIWL_BSS;

typedef enum _IWL_LINK_STATE
{
    IwlLinkIdle,
    IwlLinkAuthenticating,
    IwlLinkAssociating,
    IwlLinkAssociated
} IWL_LINK_STATE;

typedef enum _IWL_COMMAND
{
    IwlCommandNone,
    IwlCommandScan,
    IwlCommandConnect,
    IwlCommandDisconnect,
    IwlCommandReset
} IWL_COMMAND;

typedef struct _IWL_ADAPTER
{
    NDIS_HANDLE MiniportAdapterHandle;
    NDIS_HANDLE DmaHandle;
    NDIS_HANDLE InterruptHandle;
    PUCHAR Registers;
    NDIS_PHYSICAL_ADDRESS RegisterPhysical;
    ULONG RegisterLength;
    BOOLEAN HasInterrupt;
    ULONG MsiMessages;
    /* The interrupt mode the device is programmed in (IwlRegisterInterrupt): MSI-X when the bus
     * left the function's MSI-X capability enabled and NDIS connected its message, else the
     * single-message MSI mode; the enabled cause sets the mapping left (IwlMsixConfigure, read
     * back from the mask registers) */
    BOOLEAN MsixEnabled;
    ULONG MsixFhInit;
    ULONG MsixHwInit;
    /* The first interrupt on each MSI-X vector (IwlIsr): taken once per vector, the cause
     * registers as read, printed by the worker (IwlLogMsixFirst) */
    volatile LONG MsixFirstTaken[IWL_MSIX_VECTORS_MAX];
    ULONG MsixFirstFh[IWL_MSIX_VECTORS_MAX];
    ULONG MsixFirstHw[IWL_MSIX_VECTORS_MAX];
    ULONG MsixFirstInt[IWL_MSIX_VECTORS_MAX];
    ULONG MsixFirstCauses[IWL_MSIX_VECTORS_MAX];
    ULONG HwRev;
    ULONG HwRfId;
    volatile BOOLEAN DeviceEnabled;
    volatile BOOLEAN FirmwareAlive;
    volatile BOOLEAN FirmwareDead;
    /* the restart after an assert (iwlrst.h): the command thread restarts the firmware while
     * RestartQueued is set (IwlMarkFirmwareDead admits it against the policy), and holds the worker
     * off the device while Restarting, the worker counting its passes through the device */
    BOOLEAN RestartQueued;
    volatile BOOLEAN Restarting;
    volatile LONG WorkerInPass;
    /* the worker's step through its pass: the phase, when it began, when the pass began and the
     * longest phase of the pass (IwlWorkerPhase); the receive stall the watchdog reports on */
    volatile LONG WorkerPhase;
    ULONGLONG WorkerPhaseTick;
    ULONGLONG WorkerPassTick;
    ULONG WorkerLongestPhase;
    ULONGLONG WorkerLongestMs;
    ULONGLONG RxStallTick;
    ULONGLONG RxStallPrintTick;
    IWL_RESTART_POLICY Restart;
    volatile LONG PendingCauses;
    ULONG IntMask;
    LARGE_INTEGER KickTick;
    volatile BOOLEAN Loading;
    volatile LONG LoadTraceLines;
    ULONG LastLoadCauses;
    ULONG LoadCausesSeen;
    /* The waiter's receive samples during the alive wait (IwlLogRxSample): the closed count last
     * seen, the lines spent, the receive engine's status (RFH_GEN_STATUS_AX210) as last read since
     * the restock with its lines spent, and whether the restock happened at all; reset at the kick */
    ULONG RxClosedSeen;
    volatile LONG RxTraceLines;
    volatile LONG RxRestockLines;
    ULONG RfhSeen;
    volatile LONG RfhLines;
    volatile BOOLEAN RxRestocked;
    /* the first restock is taken once, by the service routine or by the worker, whichever sees the
     * ALIVE cause first (InterlockedCompareExchange) */
    volatile LONG RxRestockTaken;
    /* The load's first write pointer (IwlRestockRx): the word written and the millisecond it went
     * out, and whether the alive wait wrote it a second time (IwlLogRxSample); reset at the kick */
    ULONG RxWrptrValue;
    ULONG RxRestockMs;
    volatile LONG RxWrptrAgain;
    /* The frames the worker dispatched this load (IwlServiceRx), the lines spent; reset at the kick */
    volatile LONG RxFrameLines;
    /* The device's receive interrupt as the alive wait first saw it (IwlLogRxSample), and the
     * alias comparison lines spent; reset at the kick */
    BOOLEAN RxIntSeen;
    volatile LONG RxAliasLines;
    /* A non-cached second mapping of the receive status page and of the used ring's first page
     * (IwlMapRxAlias), read by the alive wait beside the normal mapping */
    PUCHAR RxStatusNc;
    PUCHAR RxUsedNc;
    /* Entries of the interrupt service routine and of its DPC, counted from the start so the
     * boot lines tell whether the device's interrupts reach the driver at all */
    volatile LONG IsrEntries;
    volatile LONG DpcEntries;
    /* Every cause set the service routine saw (IwlIsr), OR-ed as they came and read by the
     * worker's load line beside its own cause set: a bit the line carries in int and not in
     * isr-seen reached the worker by its poll of CSR_INT or by the table alone, not as an
     * interrupt the service routine took; reset at the kick */
    volatile LONG IsrSeenCauses;
    /* The interrupt-cause table in DRAM (iwlict.h): its block, allocated with the rings, the
     * reader's index, whether the device is told to use it (IwlIctReset, IwlIctDisable), the lock
     * the service routines read it under, and the lines spent on causes the table alone carried */
    IWL_DMA IctTable;
    ULONG IctIndex;
    BOOLEAN IctEnabled;
    NDIS_SPIN_LOCK IctLock;
    volatile LONG IctTraceLines;
    /* what the service routine saw when only the table carried the interrupt: counted there at
     * device level, printed by the worker */
    volatile LONG IctIsrOnlyCount;
    ULONG IctIsrOnlyCause;
    ULONG IctIsrRaw;
    ULONG IctIsrPrinted;

    IWL_FIRMWARE Fw;
    IWL_DMA FwDram[IWL_FW_MAX_SECTIONS * 3];
    ULONG FwDramCount;
    ULONG FwDramImageCount;
    IWL_DMA ImlDma;
    IWL_DMA ContextInfo;
    IWL_DMA PrphInfo;
    IWL_DMA PrphScratch;
    IWL_DMA PnvmDesc;
    IWL_DMA PnvmDram[IWL_PNVM_MAX_CHUNKS];
    ULONG PnvmDramCount;
    ULONG SkuId[3];

    IWL_DMA RxFreeBd;
    IWL_DMA RxUsedBd;
    IWL_DMA RxStatus;
    IWL_DMA RxChunks[IWL_RB_CHUNKS];
    PUCHAR RbVa[IWL_RX_POSTED];
    ULONGLONG RbPa[IWL_RX_POSTED];
    ULONG RxRead;
    ULONG RxWrite;
    ULONG RxInvalid;         /* receive entries met without a buffer; the first and every 1024th is logged */
    BOOLEAN RxSkipFragment;

    IWL_TXQ CmdQueue;
    IWL_DMA CmdBuffers;
    KMUTEX CommandLock;
    KEVENT CommandDone;
    volatile LONG CommandWaiting;
    USHORT CommandSequence;
    PVOID CommandResponse;
    ULONG CommandResponseLength;
    ULONG CommandReturned;

    KEVENT NotifEvent;
    IWL_WAIT Wait;
    UCHAR NotifGroup;
    UCHAR NotifCommand;
    ULONG NotifLength;
    UCHAR NotifData[IWL_NOTIF_MAX];
    /* The error-table addresses of the last ALIVE (iwlhw.h IWL_ALIVE_*_ERR_TABLE); 0 = none */
    ULONG ErrorTableLmac[2];
    ULONG ErrorTableUmac;

    IWL_TXQ MgmtQueue;
    IWL_TXQ DataQueue;
    NDIS_SPIN_LOCK TxLock;
    USHORT TxSequence;
    BOOLEAN StationAdded;
    BOOLEAN LinkActive;
    /* the join's session protection started and not ended yet (mac.c IwlProtectSession, IwlEndSession) */
    BOOLEAN SessionProtected;
    BOOLEAN MacAdded;
    BOOLEAN PhyAdded;
    UCHAR ValidTxChains;
    UCHAR ValidRxChains;
    UCHAR Channels2G[14];
    ULONG Channels2GCount;
    UCHAR Channels5G[40];
    ULONG Channels5GCount;
    ULONG ScanUid;
    ULONG RxChannel;
    /* the scan whose first received MPDU was logged whole (rx.c IwlHandleRxMpdu): ScanUid once done */
    ULONG RxLoggedScan;

    PKTHREAD WorkerThread;
    KEVENT WorkerEvent;
    KEVENT WorkerStopped;
    volatile BOOLEAN WorkerStop;
    BOOLEAN AllBeacons;

    UCHAR CurrentChannel;
    UCHAR PermanentAddress[IWL_ADDRESS_LENGTH];
    UCHAR CurrentAddress[IWL_ADDRESS_LENGTH];
    UCHAR Bssid[IWL_ADDRESS_LENGTH];
    USHORT Aid;
    USHORT BeaconInterval;

    NDIS_SPIN_LOCK Lock;
    NDIS_SPIN_LOCK TxQueueLock;
    BOOLEAN HardwareReady;
    PKTHREAD CommandThread;
    KEVENT CommandEvent;
    KEVENT CommandStopped;
    volatile BOOLEAN CommandStop;
    BOOLEAN ScanQueued;
    BOOLEAN ConnectQueued;
    BOOLEAN DisconnectQueued;
    DOT11_SSID ScanSsid;

    IWL_BSS Bss[IWL_MAX_BSS];
    ULONG BssCount;
    BOOLEAN Scanning;

    ULONG OperationMode;
    DOT11_PHY_TYPE CurrentPhyType;
    ULONG PacketFilter;
    BOOLEAN RadioOn;
    BOOLEAN AutoConfigEnabled;
    ULONG RtsThreshold;
    ULONG FragmentationThreshold;
    DOT11_SSID DesiredSsid;
    BOOLEAN HaveDesiredSsid;
    UCHAR DesiredBssid[IWL_ADDRESS_LENGTH];
    BOOLEAN HaveDesiredBssid;
    DOT11_BSS_TYPE DesiredBssType;
    DOT11_AUTH_ALGORITHM AuthAlgorithm;
    DOT11_CIPHER_ALGORITHM UnicastCipher;
    DOT11_CIPHER_ALGORITHM MulticastCipher;
    /* the privacy exemption list of OID_DOT11_PRIVACY_EXEMPTION_LIST (iwlsec.h), under Lock */
    IWL_PRIVACY_EXEMPTION PrivacyExemption[IWL_PRIVACY_EXEMPTIONS];
    ULONG PrivacyExemptionCount;

    IWL_LINK_STATE LinkState;
    IWL_BSS_RATES LinkRates;      /* the joined BSS's basic rates, preamble mode, slot time and HT
                                   * (iwllink.h IwlBssRates), the LINK_CONFIG's until the next join */
    UCHAR ConnectedBssid[IWL_ADDRESS_LENGTH];
    ULONG ConnectedChannel;
    USHORT AssociationId;
    LONG ConnectedRssi;
    IWL_DISC DisconnectOid;        /* the held OID_DOT11_DISCONNECT_REQUEST */
    ULONG LinkQuality;            /* last indicated, 0..100 from ConnectedRssi */
    ULONGLONG LinkQualityTime;   /* interrupt time of the last indication */
    ULONG TxRateMask;
    ULONGLONG LastBeaconTime;
    ULONGLONG LastDataTime;       /* interrupt time of the last data frame of the BSS indicated (IwlReceiveData) */
    BOOLEAN BeaconLossHeld;        /* the watchdog kept the link for its data and said so once */
    ULONGLONG CountersTime;      /* interrupt time of the last counters line (IwlCheckLink) */
    KEVENT MlmeEvent;
    KEVENT SaeEvent;
    BOOLEAN SaeParamsValid;
    NWIFI_SAE_PARAMS SaeParams;
    USHORT SaeSequence;
    BOOLEAN SaeH2e;
    ULONG SaeFrameLength;
    UCHAR SaeFrame[NWIFI_SAE_MAX_FRAME];
    UCHAR MlmeExpect;
    USHORT MlmeStatus;
    USHORT MlmeAid;
    ULONG AssocRequestIeLength;
    UCHAR AssocRequestIes[IWL_MAX_IE_BYTES];
    ULONG AssocResponseIeLength;
    UCHAR AssocResponseIes[IWL_MAX_IE_BYTES];
    BOOLEAN PmfActive;
    BOOLEAN SoftwareCrypto;
    BOOLEAN MgmtKeyValid;
    ULONGLONG DataRxPn;
    BOOLEAN GroupKeyValid[4];
    UCHAR GroupKey[4][16];
    ULONGLONG GroupRxPn[4];
    UCHAR MgmtTk[16];
    ULONGLONG MgmtTxPn;
    ULONGLONG MgmtRxPn;
    BOOLEAN SaQueryPending;
    USHORT SaQueryId;
    ULONGLONG SaQueryDeadline;
    BOOLEAN IgtkValid;
    USHORT IgtkKeyId;
    UCHAR Igtk[16];
    ULONGLONG IgtkRxIpn;

    NDIS_HANDLE RxNblPool;
    PNET_BUFFER_LIST TxQueueHead;
    PNET_BUFFER_LIST TxQueueTail;
    volatile BOOLEAN Halting;
    volatile BOOLEAN DataPathRunning;
    volatile LONG RxIndicated;
    volatile LONG TxPending;
    BOOLEAN HoldRx;
    PNET_BUFFER_LIST HeldRxHead;
    PNET_BUFFER_LIST HeldRxTail;
    ULONG HeldRxCount;
    UCHAR TxFrame[IWL_MAX_80211_FRAME + 32];
    UCHAR RxFrame[IWL_RB_SIZE];

    ULONG64 TxOk;
    ULONG64 TxError;
    /* the places a send failed from, each logged once (iwlbe.c IwlLogSendFailure) */
    ULONG TxFailedAt[8];
    PCSTR TxFailedFile[8];
    ULONG64 TxBytes;
    ULONG64 RxOk;
    ULONG64 RxError;
    ULONG64 RxBytes;
} IWL_ADAPTER, *PIWL_ADAPTER;

extern NDIS_OID IwlSupportedOids[];
extern ULONG IwlSupportedOidCount;

FORCEINLINE
ULONG
IwlLe32(
    _In_reads_bytes_(4) const UCHAR *Data)
{
    return Data[0] | ((ULONG)Data[1] << 8) | ((ULONG)Data[2] << 16) | ((ULONG)Data[3] << 24);
}

FORCEINLINE
USHORT
IwlLe16(
    _In_reads_bytes_(2) const UCHAR *Data)
{
    return (USHORT)(Data[0] | (Data[1] << 8));
}

FORCEINLINE
VOID
IwlPutLe16(
    _Out_writes_bytes_(2) PUCHAR Data,
    _In_ ULONG Value)
{
    Data[0] = (UCHAR)Value;
    Data[1] = (UCHAR)(Value >> 8);
}

FORCEINLINE
VOID
IwlPutLe32(
    _Out_writes_bytes_(4) PUCHAR Data,
    _In_ ULONG Value)
{
    Data[0] = (UCHAR)Value;
    Data[1] = (UCHAR)(Value >> 8);
    Data[2] = (UCHAR)(Value >> 16);
    Data[3] = (UCHAR)(Value >> 24);
}

FORCEINLINE
VOID
IwlPutLe64(
    _Out_writes_bytes_(8) PUCHAR Data,
    _In_ ULONGLONG Value)
{
    IwlPutLe32(Data, (ULONG)Value);
    IwlPutLe32(Data + 4, (ULONG)(Value >> 32));
}

FORCEINLINE
ULONG
IwlRead32(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Offset)
{
    return READ_REGISTER_ULONG((volatile ULONG *)(Adapter->Registers + Offset));
}

FORCEINLINE
VOID
IwlWrite32(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Offset,
    _In_ ULONG Value)
{
    WRITE_REGISTER_ULONG((volatile ULONG *)(Adapter->Registers + Offset), Value);
}

FORCEINLINE
VOID
IwlWrite8(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Offset,
    _In_ UCHAR Value)
{
    WRITE_REGISTER_UCHAR((volatile PUCHAR)(Adapter->Registers + Offset), Value);
}

FORCEINLINE
VOID
IwlSetBits(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Offset,
    _In_ ULONG Bits)
{
    IwlWrite32(Adapter, Offset, IwlRead32(Adapter, Offset) | Bits);
}

FORCEINLINE
VOID
IwlClearBits(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Offset,
    _In_ ULONG Bits)
{
    IwlWrite32(Adapter, Offset, IwlRead32(Adapter, Offset) & ~Bits);
}

FORCEINLINE
ULONGLONG
IwlDmaAddress(
    _In_ const IWL_DMA *Dma)
{
    return (ULONGLONG)Dma->Pa.QuadPart;
}

/* iwlbe.c */
PVOID
IwlAllocate(
    _In_ SIZE_T Size);

VOID
IwlFree(
    _In_opt_ PVOID Buffer);

VOID
IwlSleep(
    _In_ ULONG Milliseconds);

VOID
IwlWakeCommand(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlTxPump(
    _In_ PIWL_ADAPTER Adapter);

/* trans.c */
NDIS_STATUS
IwlMapResources(
    _In_ PIWL_ADAPTER Adapter,
    _In_opt_ PNDIS_RESOURCE_LIST Resources);

VOID
IwlUnmapResources(
    _In_ PIWL_ADAPTER Adapter);

NDIS_STATUS
IwlRegisterInterrupt(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlDeregisterInterrupt(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlStartWorker(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlStopWorker(
    _In_ PIWL_ADAPTER Adapter);

BOOLEAN
IwlAllocDma(
    _In_ PIWL_ADAPTER Adapter,
    _Out_ PIWL_DMA Dma,
    _In_ ULONG Length,
    _In_ BOOLEAN Cached);

VOID
IwlFreeDma(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_DMA Dma);

VOID
IwlWritePrph(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Address,
    _In_ ULONG Value);

NTSTATUS
IwlStartHardware(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlStopDevice(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlAllocateRings(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlFreeRings(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlKickFirmware(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlLogBootState(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PCSTR Reason);

/* One line of the control registers and the peripheral-information page while the firmware boots:
 * no peripheral access, nothing that could disturb the boot. */
VOID
IwlLogBootSample(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Seconds);

/* A receive sample of the alive wait (ucode.c): the interrupt registers at every sample, one line
 * at the first receive interrupt the device shows; the alias comparison beside the normal mapping
 * at the first sample with a closed count and the two after it; then lines only while the status
 * word's closed count changes, at most IWL_RX_TRACE_MAX in all */
VOID
IwlLogRxSample(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Milliseconds);

/* The non-cached alias of the receive status page and of the used ring's first page: mapped
 * once the rings exist, unmapped at halt before the rings go; FALSE when a page did not map */
BOOLEAN
IwlMapRxAlias(
    _Inout_ PIWL_ADAPTER Adapter);

VOID
IwlUnmapRxAlias(
    _Inout_ PIWL_ADAPTER Adapter);

/* The error-table addresses of the ALIVE notification last delivered */
VOID
IwlNoteAliveErrorTables(
    _In_ PIWL_ADAPTER Adapter);

ULONG
IwlMillisecondsSince(
    _In_ PIWL_ADAPTER Adapter,
    _In_ LARGE_INTEGER Since);

/* At the end of an unsuccessful wait: the receive rings and the first receive buffer as the
 * device left them, and the interrupt capability the bus gave the function */
VOID
IwlLogBootEnd(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlFirmwareAlive(
    _In_ PIWL_ADAPTER Adapter);

/* A restart against the policy for a firmware that is dead: queued for the command thread, or the
 * policy exhausted and the adapter stays down with one line (trans.c; IwlMarkFirmwareDead calls it
 * at the assert, the restart that fails to boot calls it again) */
VOID
IwlQueueRestart(
    _In_ PIWL_ADAPTER Adapter);

/* The interrupt causes the device shows now, acknowledged (trans.c): before a restart's kick, so the
 * dying firmware's error cause does not reach the worker's first pass after the kick and get read as
 * the new firmware's */
VOID
IwlAcknowledgeCauses(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlLoadPnvmDram(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_(Count) const IWL_SECTION *Chunks,
    _In_ ULONG Count);

VOID
IwlArmNotification(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Group,
    _In_ UCHAR Command);

NTSTATUS
IwlWaitNotification(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG TimeoutMs);

/* The same wait; with Disarm false a timeout leaves the notification armed for a later slice */
NTSTATUS
IwlWaitNotificationEx(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG TimeoutMs,
    _In_ BOOLEAN Disarm);

NTSTATUS
IwlSendCommand(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Group,
    _In_ UCHAR Command,
    _In_reads_bytes_opt_(Length) const VOID *Data,
    _In_ ULONG Length,
    _Out_writes_bytes_opt_(ResponseLength) PVOID Response,
    _In_ ULONG ResponseLength,
    _Out_opt_ PULONG Returned);

NTSTATUS
IwlAllocateTxQueue(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue,
    _In_ UCHAR Tid);

VOID
IwlReleaseTxQueue(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue,
    _In_ UCHAR Tid,
    _In_ BOOLEAN TellFirmware);

NTSTATUS
IwlQueueFrame(
    _In_ PIWL_ADAPTER Adapter,
    _Inout_ PIWL_TXQ Queue,
    _In_reads_bytes_(HeaderLength) const UCHAR *Header,
    _In_ ULONG HeaderLength,
    _In_reads_bytes_(PayloadLength) const UCHAR *Payload,
    _In_ ULONG PayloadLength,
    _In_ ULONG RateFlags,
    _In_ ULONG TxFlags);

VOID
IwlReclaimTx(
    _In_ PIWL_ADAPTER Adapter,
    _In_ USHORT QueueId,
    _In_ USHORT Ssn);

/* trans.c: the name of a worker phase for the log lines */
PCSTR
IwlWorkerPhaseName(
    _In_ ULONG Phase);

/* The worker's step into a phase: the time the last phase took is kept when it was the longest of
 * the pass (the interrupt time moves a clock tick at a time, so a phase under a tick counts as
 * nothing), then the phase and its start are the new ones.  Called by the worker alone; the
 * watchdog reads the phase and the pass's start without a lock, for the log line alone */
FORCEINLINE
VOID
IwlWorkerPhase(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG Phase)
{
    ULONGLONG Now = KeQueryInterruptTime();

    if (Now - Adapter->WorkerPhaseTick > Adapter->WorkerLongestMs)
    {
        Adapter->WorkerLongestMs = Now - Adapter->WorkerPhaseTick;
        Adapter->WorkerLongestPhase = (ULONG)Adapter->WorkerPhase;
    }
    Adapter->WorkerPhaseTick = Now;
    InterlockedExchange(&Adapter->WorkerPhase, (LONG)Phase);
}

/* ucode.c */
NTSTATUS
IwlLoadFirmwareFile(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlBootFirmware(
    _In_ PIWL_ADAPTER Adapter);

/* The boot after the kick (trans.c IwlKickFirmware sent the image on its way): the ALIVE wait, then
 * the PNVM, the init sequence, the configuration and the interface; the restart (mlme.c
 * IwlRestartFirmware) kicks between the two, so the worker is held off the device through the kick
 * alone */
NTSTATUS
IwlWaitAliveKicked(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlBootFirmwareKicked(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlReadMacAddress(
    _In_ PIWL_ADAPTER Adapter);

/* mac.c */
NTSTATUS
IwlVifInit(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlSetRxFilter(
    _In_ PIWL_ADAPTER Adapter,
    _In_ BOOLEAN AllBeacons);

/* The contexts of a join, in the reference's order for a station before it authenticates: the MAC
 * context, the PHY context on the BSS's channel, then the link made active with its rates and QoS
 * parameters (mac.c) */
NTSTATUS
IwlVifJoin(
    _In_ PIWL_ADAPTER Adapter,
    _In_ UCHAR Channel,
    _In_reads_bytes_(IWL_ADDRESS_LENGTH) const UCHAR *Bssid,
    _In_ USHORT BeaconInterval,
    _In_ UCHAR DtimPeriod,
    _In_ const IWL_BSS_RATES *Rates);

/* The link after the association: the station with its AID, the MAC context associated, the
 * beacon timing set once (mac.c) */
NTSTATUS
IwlVifAssociated(
    _In_ PIWL_ADAPTER Adapter,
    _In_ USHORT Aid,
    _In_ USHORT BeaconInterval,
    _In_ UCHAR DtimPeriod,
    _In_ const IWL_BSS_RATES *Rates);

/* The link taken down: the station, the link inactive, the MAC context not associated (mac.c) */
VOID
IwlVifClearLink(
    _In_ PIWL_ADAPTER Adapter);

NTSTATUS
IwlVifSetRates(
    _In_ PIWL_ADAPTER Adapter,
    _In_ ULONG RateMask);

NTSTATUS
IwlFirmwareScan(
    _In_ PIWL_ADAPTER Adapter,
    _In_opt_ PDOT11_SSID Ssid);

NTSTATUS
IwlTxFrame(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length,
    _In_ BOOLEAN Management,
    _In_ BOOLEAN Wait);

/* rx.c */
VOID
IwlHandlePacket(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) PUCHAR Packet,
    _In_ ULONG Length);

/* iwlbe.c: a send's failure logged once per place it comes from */
VOID
IwlLogSendFailure(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PCSTR File,
    _In_ ULONG Line,
    _In_ NTSTATUS Status);

NTSTATUS
IwlSendNetBuffer(
    _In_ PIWL_ADAPTER Adapter,
    _In_ PNET_BUFFER NetBuffer,
    _In_ USHORT SendAction);

/* The protection of a frame about to go out (iwlsec.h IwlTxProtection), decided under the lock from
 * the stored privacy exemption list and the keys; a protected frame gets the pairwise key and the
 * next transmit PN (rx.c) */
IWL_TX_PROTECT
IwlFrameProtection(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length,
    _In_ ULONG HeaderLength,
    _In_ USHORT SendAction,
    _Out_writes_bytes_(16) PUCHAR Tk,
    _Out_ PULONGLONG Pn);

/* mlme.c and oid.c */
ULONG
IwlFrameHeaderLength(
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length);

VOID
IwlClearKeys(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlMlmeUpdateRssi(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(IWL_ADDRESS_LENGTH) const UCHAR* Transmitter,
    _In_ LONG Rssi);

VOID
IwlMlmeReceive(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length,
    _In_ LONG Rssi,
    _In_ BOOLEAN HwDecrypted);

VOID
IwlReceiveData(
    _In_ PIWL_ADAPTER Adapter,
    _In_reads_bytes_(Length) const UCHAR *Frame,
    _In_ ULONG Length,
    _In_ LONG Rssi,
    _In_ ULONG Rate);

VOID
IwlIndicateLinkState(
    _In_ PIWL_ADAPTER Adapter,
    _In_ BOOLEAN Connected);

VOID
IwlIndicateDot11Status(
    _In_ PIWL_ADAPTER Adapter,
    _In_ NDIS_STATUS StatusCode,
    _In_reads_bytes_opt_(BufferSize) PVOID Buffer,
    _In_ ULONG BufferSize);

/* The held OID_DOT11_DISCONNECT_REQUEST: completed after the disassociation
 * indication (IwlDisconnectIndicated, from IwlLeave), by the command thread's
 * watchdog when none came, or with a failure at halt. */
VOID
IwlDisconnectIndicated(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlDisconnectWatchdog(
    _In_ PIWL_ADAPTER Adapter);

VOID
IwlDisconnectCancel(
    _In_ PIWL_ADAPTER Adapter);

ULONG
IwlBuildBssList(
    _In_ PIWL_ADAPTER Adapter,
    _Out_writes_bytes_opt_(BufferLength) PUCHAR Buffer,
    _In_ ULONG BufferLength,
    _Out_ PULONG BytesNeeded);

ULONG
IwlChannelToFrequency(
    _In_ ULONG Channel);

VOID
NTAPI
IwlCommandThread(
    _In_ PVOID Context);

NDIS_STATUS
NTAPI
IwlMiniportOidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_OID_REQUEST OidRequest);

VOID
NTAPI
IwlMiniportCancelOidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PVOID RequestId);

VOID
NTAPI
IwlMiniportReturnNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ ULONG ReturnFlags);
