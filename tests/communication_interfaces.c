/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file communication_interfaces.c
 * @brief Check communication services, callbacks and read-only tables.
 */

#include "acceptance/rx_trace.h"

#include "Can.h"
#include "Can_GeneralTypes.h"
#include "SchM_Com.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "Det.h"
#include "CanIf.h"
#include "CanSM_CanIf.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "LSduR_CanIf.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "LSduR_PduR.h"
#include "PduR_LSduR.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "PduR_Com.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"

/* Check declarations without linking any callbacks or configuration objects. */
#define CHECK_POINTER(expr, expected) \
    _Static_assert(_Generic((expr), expected: 1, default: 0), \
                   #expr " must match " #expected)

/** @brief Driver callback shared by CanIf and its acceptance observer. */
typedef void (*can_indication)(const Can_HwType *, const PduInfoType *);

/** @brief Receive callback shared by the routers and Com. */
typedef void (*rx_indication)(PduIdType, const PduInfoType *);

/** @brief Runtime report forwarded by the RX-04 observer. */
typedef Std_ReturnType (*runtime_report)(uint16, uint8, uint8, uint8);

CHECK_POINTER(&Det_ReportRuntimeError, runtime_report);
CHECK_POINTER(&trace_runtime_error, runtime_report);
CHECK_POINTER(&CanSM_ControllerModeIndication,
              void (*)(uint8, Can_ControllerStateType));
CHECK_POINTER(&CanIf_RxIndication, can_indication);
CHECK_POINTER(&LSduR_CanIfRxIndication, rx_indication);
CHECK_POINTER(&PduR_LSduRRxIndication, rx_indication);
_Static_assert(COM_UNINIT == 0, "Reset must select COM_UNINIT");
CHECK_POINTER(&Com_GetStatus, Com_StatusType (*)(void));
CHECK_POINTER(&Com_IpduGroupStart, void (*)(uint16, boolean));
CHECK_POINTER(&Com_IpduGroupStop, void (*)(uint16));
CHECK_POINTER(&Com_EnableReceptionDM, void (*)(uint16));
CHECK_POINTER(&Com_DisableReceptionDM, void (*)(uint16));
CHECK_POINTER(&Com_MainFunctionRx_Host, void (*)(void));
CHECK_POINTER(&Com_RxIndication, rx_indication);
CHECK_POINTER(&Com_ReceiveSignal, uint8 (*)(uint16, void *));
#if COM_ENABLE_SIGNAL_GROUP_ARRAY_API == STD_ON
CHECK_POINTER(&Com_ReceiveSignalGroupArray,
              uint8 (*)(Com_SignalGroupIdType, uint8 *));
CHECK_POINTER(&Com_SendSignalGroupArray,
              uint8 (*)(Com_SignalGroupIdType, const uint8 *));
#endif /* COM_ENABLE_SIGNAL_GROUP_ARRAY_API == STD_ON */
CHECK_POINTER(&Com_ReceiveSignalGroup, uint8 (*)(Com_SignalGroupIdType));
CHECK_POINTER(&Com_ReceiveDynSignal,
              uint8 (*)(Com_SignalIdType, void *, uint32 *));

/* Renaming calls in separate translation units must preserve the ABI. */
CHECK_POINTER(&trace_canif, can_indication);
CHECK_POINTER(&trace_lsdur, rx_indication);
CHECK_POINTER(&trace_pdur, rx_indication);
CHECK_POINTER(&trace_com, rx_indication);

CHECK_POINTER(&CanIf_RxPdus[0], const CanIf_RxPduConfigType *);
CHECK_POINTER(&LSduR_RxDestinations[0], const PduIdType *);
CHECK_POINTER(&PduR_RxDestinations[0], const PduIdType *);
CHECK_POINTER(&Com_RxIPdus[0], const Com_RxIPduConfigType *);
CHECK_POINTER(&Com_RxSignalRefs[0], const Com_SignalIdType *);
CHECK_POINTER(&Com_RxSignalConfigs[0], const Com_SignalConfigType *);

/** @brief Direct 1:1 request shared by the routers and CanIf. */
typedef Std_ReturnType (*transmit)(PduIdType, const PduInfoType *);

/** @brief Upper layers receive the result along with the local handle. */
typedef void (*confirmation)(PduIdType, Std_ReturnType);

CHECK_POINTER(&Com_InvalidateSignal, uint8 (*)(Com_SignalIdType));
CHECK_POINTER(&Com_SendSignalGroup, uint8 (*)(Com_SignalGroupIdType));
CHECK_POINTER(&Com_InvalidateSignalGroup, uint8 (*)(Com_SignalGroupIdType));
CHECK_POINTER(&Com_SendSignal, uint8 (*)(Com_SignalIdType, const void *));
CHECK_POINTER(&Com_SendDynSignal,
              uint8 (*)(Com_SignalIdType, const void *, uint32));
CHECK_POINTER(&Com_MainFunctionTx_Host, void (*)(void));
CHECK_POINTER(&PduR_ComTransmit, transmit);
CHECK_POINTER(&LSduR_PduRTransmit, transmit);
CHECK_POINTER(&CanIf_Transmit, transmit);
CHECK_POINTER(&Can_Write,
              Std_ReturnType (*)(Can_HwHandleType, const Can_PduType *));
CHECK_POINTER(&CanIf_TxConfirmation, void (*)(PduIdType));
CHECK_POINTER(&LSduR_CanIfTxConfirmation, confirmation);
CHECK_POINTER(&PduR_LSduRTxConfirmation, confirmation);
CHECK_POINTER(&Com_TxConfirmation, confirmation);
CHECK_POINTER(&Com_TriggerTransmit,
              Std_ReturnType (*)(PduIdType, PduInfoType *));

CHECK_POINTER(&CanIf_TxPdus[0], const CanIf_TxPduConfigType *);
CHECK_POINTER(&LSduR_TxDestinations[0], const PduIdType *);
CHECK_POINTER(&LSduR_TxConfirmations[0], const PduIdType *);
CHECK_POINTER(&PduR_TxDestinations[0], const PduIdType *);
CHECK_POINTER(&PduR_TxConfirmations[0], const PduIdType *);
#if COM_TX_IPDU_COUNT > 0u
#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
CHECK_POINTER(Com_TxTimeoutCallbacks[0], void (*)(uint16));
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
CHECK_POINTER(&Com_SwitchIpduTxMode, void (*)(PduIdType, boolean));
CHECK_POINTER(&Com_TxIPdus[0], const Com_TxIPduConfigType *);
CHECK_POINTER(&Com_TxSignalRefs[0], const Com_SignalIdType *);
CHECK_POINTER(&Com_TxSignalConfigs[0], const Com_TxSignalConfigType *);
#endif /* COM_TX_IPDU_COUNT > 0u */
