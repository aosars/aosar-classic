/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_rx.c
 * @brief Validate the linked host tables before using the selected ECU.
 */

#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "Com_Cfg.h"
#include "Com_RxConfig.h"
#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "Std_Types.h"

#include <stdio.h>
#include <stdlib.h>

int main(void)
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
