/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_config.c
 * @brief Validate the linked host tables before using the selected ECU.
 */

#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "Std_Types.h"

#include <stdio.h>
#include <stdlib.h>

static int check_rx(void)
{
    boolean assigned[COM_RX_SIGNAL_COUNT] = { FALSE };

    if (CanIf_RxPduCount != CANIF_RX_PDU_COUNT ||
        LSduR_RxDestinationCount != LSDUR_RX_ROUTE_COUNT ||
        PduR_RxDestinationCount != PDUR_RX_ROUTE_COUNT ||
        Com_RxIPduCount != COM_RX_IPDU_COUNT ||
        Com_RxSignalCount != COM_RX_SIGNAL_COUNT) {
        fputs("Receive table counts disagree with ECU headers\n", stderr);
        return EXIT_FAILURE;
    }

    /* This ECU profile covers every receive handle exactly once.
     * The modules only validate their own outgoing references. */
    if (CanIf_RxPduCount != LSduR_RxDestinationCount ||
        LSduR_RxDestinationCount != PduR_RxDestinationCount ||
        PduR_RxDestinationCount != Com_RxIPduCount) {
        fputs("Incomplete one-to-one host receive paths\n", stderr);
        return EXIT_FAILURE;
    }

    for (uint32 index = 0u; index < CanIf_RxPduCount; ++index) {
        const CanIf_RxPduConfigType *filter = &CanIf_RxPdus[index];
        const PduIdType input = filter->LSduRId;

        if (!CanIf_IsValidRxFilter(filter)) {
            fprintf(stderr, "Invalid CanIf filter %u\n", (unsigned)index);
            return EXIT_FAILURE;
        }

        if (input >= LSduR_RxDestinationCount) {
            fprintf(stderr, "CanIf filter %u references LSduR input %u\n",
                    (unsigned)index, (unsigned)input);
            return EXIT_FAILURE;
        }

        const uint32 prior = CanIf_FirstRxConflict(index);
        if (prior != index) {
            fprintf(stderr, "CanIf filters %u and %u share a %s\n",
                    (unsigned)prior, (unsigned)index,
                    CanIf_RxPdus[prior].LSduRId == input ? "destination"
                                                         : "filter key");
            return EXIT_FAILURE;
        }

        const PduIdType route = LSduR_RxDestinations[input];
        if (route >= PduR_RxDestinationCount) {
            fprintf(stderr, "Invalid LSduR route %u\n", (unsigned)input);
            return EXIT_FAILURE;
        }

        const PduIdType ipdu = PduR_RxDestinations[route];
        if (ipdu >= Com_RxIPduCount) {
            fprintf(stderr, "Invalid PduR route %u\n", (unsigned)route);
            return EXIT_FAILURE;
        }

        /* A repeated route reuses at least one signal. CFG-03 also
         * requires every signal to fit the shortest accepted frame. */
        if (!Com_ValidateRxIPdu(&Com_RxIPdus[ipdu], filter->MinLength,
                                assigned)) {
            fprintf(stderr,
                    "CanIf filter %u to Com I-PDU %u: "
                    "invalid signal layout or reference (MinLength %u)\n",
                    (unsigned)index, (unsigned)ipdu,
                    (unsigned)filter->MinLength);
            return EXIT_FAILURE;
        }
    }
    for (uint32 id = 0u; id < Com_RxSignalCount; ++id) {
        if (!assigned[id]) {
            fprintf(stderr, "Unassigned Com signal %u\n", (unsigned)id);
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}

/* A receive-only ECU may omit all transmit tables. */
#if defined(COM_TX_IPDU_COUNT) || defined(COM_TX_SIGNAL_COUNT) || \
    defined(PDUR_TX_ROUTE_COUNT) || defined(LSDUR_TX_ROUTE_COUNT) || \
    defined(CANIF_TX_PDU_COUNT)

_Static_assert(COM_TX_IPDU_COUNT > 0u &&
                   COM_TX_IPDU_COUNT <= COM_TX_SIGNAL_COUNT &&
                   COM_TX_IPDU_COUNT == PDUR_TX_ROUTE_COUNT &&
                   PDUR_TX_ROUTE_COUNT == LSDUR_TX_ROUTE_COUNT &&
                   LSDUR_TX_ROUTE_COUNT == CANIF_TX_PDU_COUNT,
               "Incomplete one-to-one host transmit paths");
/* With one HTH, 255 HRHs would require the extended hardware range
 * (SWS_Can_00429). */
_Static_assert(CANIF_HTH == CANIF_HRH_COUNT && CANIF_HRH_COUNT < 255u,
               "The host needs one HTH after the HRHs in the standard range");
_Static_assert(COM_RX_SIGNAL_COUNT < 65536u && COM_TX_SIGNAL_COUNT > 0u &&
                   COM_TX_SIGNAL_COUNT <= 65536u - COM_RX_SIGNAL_COUNT,
               "Com signal handles must fit Com_SignalIdType");

static boolean valid_tx_signals(const Com_IPduConfigType *layout,
                                boolean *assigned)
{
    uint8 occupied[COM_MAX_TX_IPDU_LENGTH] = { 0u };
    boolean triggered = FALSE;

    if (layout->Length == 0u || layout->Length > COM_MAX_TX_IPDU_LENGTH ||
        layout->FirstRef >= COM_TX_SIGNAL_COUNT ||
        layout->SignalCount > COM_TX_SIGNAL_COUNT - layout->FirstRef) {
        return FALSE;
    }

    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 id = Com_TxSignalRefs[layout->FirstRef + i];

        if (id < COM_RX_SIGNAL_COUNT) {
            return FALSE;
        }
        const uint32 index = id - COM_RX_SIGNAL_COUNT;
        if (index >= COM_TX_SIGNAL_COUNT || assigned[index]) {
            return FALSE;
        }

        const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
        if (!Com_ReserveSignal(&signal->Layout, layout->Length, occupied)) {
            return FALSE;
        }
        if (signal->TransferProperty == COM_TRIGGERED) {
            triggered = TRUE;
        } else if (signal->TransferProperty != COM_PENDING) {
            return FALSE;
        }
        assigned[index] = TRUE;
    }
    /* No periodic or explicit I-PDU trigger exists in this host profile. */
    return triggered;
}

static boolean valid_tx_route(uint32 id)
{
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];

    if (ipdu->PduRId >= PDUR_TX_ROUTE_COUNT) {
        return FALSE;
    }
    const PduIdType source = PduR_TxDestinations[ipdu->PduRId];
    if (source >= LSDUR_TX_ROUTE_COUNT) {
        return FALSE;
    }
    const PduIdType txId = LSduR_TxDestinations[source];
    if (txId >= CANIF_TX_PDU_COUNT) {
        return FALSE;
    }
    const CanIf_TxPduConfigType *frame = &CanIf_TxPdus[txId];
    if (!CanIf_IsValidTxPdu(frame) || frame->Length != ipdu->Layout.Length ||
        frame->ConfirmationId >= LSDUR_TX_ROUTE_COUNT) {
        return FALSE;
    }

    /* A round trip for every I-PDU also excludes merged host routes. */
    const PduIdType callback = LSduR_TxConfirmations[frame->ConfirmationId];
    return callback < PDUR_TX_ROUTE_COUNT &&
           PduR_TxConfirmations[callback] == id;
}
#endif /* Tx configuration present in the receive-only ECU */

int main(void)
{
    if (check_rx() != EXIT_SUCCESS) {
        return EXIT_FAILURE;
    }
#ifdef COM_TX_IPDU_COUNT
    boolean assigned[COM_TX_SIGNAL_COUNT] = { FALSE };

    for (uint32 id = 0u; id < COM_TX_IPDU_COUNT; ++id) {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];

        if (!valid_tx_signals(&ipdu->Layout, assigned)) {
            fprintf(stderr, "Invalid Com Tx signal list for I-PDU %u\n",
                    (unsigned)id);
            return EXIT_FAILURE;
        }
        if (!valid_tx_route(id)) {
            fprintf(stderr, "Invalid Com Tx route for I-PDU %u\n",
                    (unsigned)id);
            return EXIT_FAILURE;
        }
    }
    for (uint32 i = 0u; i < COM_TX_SIGNAL_COUNT; ++i) {
        if (!assigned[i]) {
            fprintf(stderr, "Unassigned Com Tx signal %u\n",
                    (unsigned)(COM_RX_SIGNAL_COUNT + i));
            return EXIT_FAILURE;
        }
    }
#endif /* defined(COM_TX_IPDU_COUNT) */
    return EXIT_SUCCESS;
}
