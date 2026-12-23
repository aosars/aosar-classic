/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_pdur_ids.c
 * @brief Check PduR initialization at the first and last bitmap words.
 */
#include "Com.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "PduR.h"
#include "PduR_LSduR.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Std_Types.h"
#include "host_det.h"

/* Keep all callbacks distinct. Only the penultimate destination changes. */
const PduIdType PduR_RxDestinations[1] = { 0u };
const uint32 PduR_RxDestinationCount = 1u;
const PduIdType PduR_TpTxConfirmations[5] = { 0u, 1u, 2u, 3u, 4u };
const PduR_TpTxRouteType PduR_TpTxRoutes[5] = {
    { 0u, TRUE, FALSE },     { 31u, TRUE, FALSE }, { 32u, TRUE, FALSE },
#if defined(TEST_DUPLICATE_TP)
    { 65535u, TRUE, FALSE },
#else
    { 65534u, TRUE, FALSE },
#endif /* defined(TEST_DUPLICATE_TP) */
    { 65535u, TRUE, FALSE },
};

static uint32 deliveries;

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    (void)RxPduId;
    (void)PduInfoPtr;
    ++deliveries;
}

int main(void)
{
    static const Det_HookType hooks[] = { &host_det_print };
    const Det_ConfigType config = { hooks, 1u, NULL_PTR, 0u };
    uint8 data = 0u;
    const PduInfoType pdu = { &data, NULL_PTR, 1u };

    Det_Init(&config);
    Det_Start();
    PduR_Init(NULL_PTR);
    /* A failed init must also block the unrelated, valid IF route.
     * With DET enabled the duplicate must stop inside PduR_Init. */
    PduR_LSduRRxIndication(0u, &pdu);
#if defined(TEST_DUPLICATE_TP)
    return (deliveries == 0u) ? 0 : 1;
#else
    return (deliveries == 1u) ? 0 : 1;
#endif /* defined(TEST_DUPLICATE_TP) */
}
