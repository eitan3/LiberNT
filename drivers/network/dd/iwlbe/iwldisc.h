/*
 * PROJECT:     LiberNT Intel BE200 Native 802.11 Miniport
 * LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
 * PURPOSE:     The held OID_DOT11_DISCONNECT_REQUEST, free of NDIS so the host tests can run
 *              it.  An ExtSTA miniport completes the request after the disassociation
 *              indication of the current link (nwifi waits for the completion and expects the
 *              indication first, msm.c); none coming, a watchdog completes it with a failure;
 *              a disconnect while not associated fails with NDIS_STATUS_INVALID_STATE, which
 *              nwifi reads as "still in INIT" or follows with a reset.  Only plain C types.
 * COPYRIGHT:   Copyright 2026 The LiberNT contributors
 */

#pragma once

/* The NDIS status values the caller completes the request with; oid.c pins them
 * to the NDIS macros. */
#define IWL_DISC_SUCCESS        0x00000000u
#define IWL_DISC_PENDING        0x00000103u
#define IWL_DISC_FAILURE        0xC0000001u
#define IWL_DISC_INVALID_STATE  0xC0000184u

typedef struct _IWL_DISC
{
    void *Request;              /* the held request while Pending */
    int Pending;                /* 0/1 */
    unsigned long long Queued;  /* the time the request was held at, in the caller's ticks */
} IWL_DISC;

/*
 * A DISCONNECT_REQUEST arrived.  Not associated: nothing is held and the status is
 * INVALID_STATE.  Associated: the request is held and PENDING is returned; a request held
 * before is superseded and handed back in *Superseded for the caller to complete (FAILURE),
 * so no request is ever lost.  Caller serialises with its lock.
 */
static inline
unsigned int
IwlDiscStart(
    IWL_DISC *Disc,
    void *Request,
    int Associated,
    unsigned long long Now,
    void **Superseded)
{
    *Superseded = 0;
    if (!Associated)
        return IWL_DISC_INVALID_STATE;
    if (Disc->Pending)
        *Superseded = Disc->Request;
    Disc->Request = Request;
    Disc->Pending = 1;
    Disc->Queued = Now;
    return IWL_DISC_PENDING;
}

/*
 * NDIS_STATUS_DOT11_DISASSOCIATION was raised for the current link: the held request, if
 * any, completes with SUCCESS.  Returns 1 and hands it back in *Request, else 0.
 */
static inline
int
IwlDiscIndicated(
    IWL_DISC *Disc,
    void **Request)
{
    *Request = 0;
    if (!Disc->Pending)
        return 0;
    *Request = Disc->Request;
    Disc->Request = 0;
    Disc->Pending = 0;
    return 1;
}

/*
 * The watchdog: a request held for Timeout ticks without an indication completes with
 * FAILURE.  Returns 1 and hands it back in *Request, else 0.
 */
static inline
int
IwlDiscTick(
    IWL_DISC *Disc,
    unsigned long long Now,
    unsigned long long Timeout,
    void **Request)
{
    *Request = 0;
    if (!Disc->Pending || Now - Disc->Queued < Timeout)
        return 0;
    *Request = Disc->Request;
    Disc->Request = 0;
    Disc->Pending = 0;
    return 1;
}

/* Halt or pause: whatever is held completes with FAILURE. */
static inline
int
IwlDiscCancel(
    IWL_DISC *Disc,
    void **Request)
{
    *Request = 0;
    if (!Disc->Pending)
        return 0;
    *Request = Disc->Request;
    Disc->Request = 0;
    Disc->Pending = 0;
    return 1;
}
