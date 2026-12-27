/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file communication_interfaces.c
 * @brief Check communication services, callbacks and read-only tables.
 */

#include "acceptance/rx_trace.h"
#include "support/check_type.h"

#include "Can.h"
#if defined(TEST_CANTP)
#include "CanTp.h"
#include "SchM_CanTp.h"
#endif /* TEST_CANTP */
#include "Can_GeneralTypes.h"
#include "SchM_Com.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "Det.h"
#include "CanIf.h"
#include "CanSM_CanIf.h"
#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "CanIf_TxConfig.h"
#include "LSduR_CanIf.h"
#include "LSduR_CanTp.h"
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "LSduR_PduR.h"
#include "PduR_LSduR.h"
#include "PduR_CanTp.h"
#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "PduR_Com.h"
#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"

/** @brief Driver callback shared by CanIf and its acceptance observer. */
typedef void (*can_indication)(const Can_HwType *, const PduInfoType *);

/** @brief Receive callback shared by the routers and Com. */
typedef void (*rx_indication)(PduIdType, const PduInfoType *);

/** @brief Runtime report forwarded by the RX-04 observer. */
typedef Std_ReturnType (*runtime_report)(uint16, uint8, uint8, uint8);

#if defined(TEST_CANTP)
CHECK_TYPE(&CanTp_Init, void (*)(const CanTp_ConfigType *));
CHECK_TYPE(&CanTp_Shutdown, void (*)(void));
CHECK_TYPE(&CanTp_Transmit, Std_ReturnType (*)(PduIdType, const PduInfoType *));
CHECK_TYPE(&CanTp_CancelTransmit, Std_ReturnType (*)(PduIdType));
CHECK_TYPE(&CanTp_CancelReceive, Std_ReturnType (*)(PduIdType));
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
CHECK_TYPE(&CanTp_ChangeParameter,
           Std_ReturnType (*)(PduIdType, TPParameterType, uint16));
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
#if (CANTP_READ_PARAMETER_API) == STD_ON
CHECK_TYPE(&CanTp_ReadParameter,
           Std_ReturnType (*)(PduIdType, TPParameterType, uint16 *));
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */
CHECK_TYPE(&CanTp_MainFunction, void (*)(void));
CHECK_TYPE(&CanTp_RxIndication, rx_indication);
CHECK_TYPE(&CanTp_TxConfirmation, void (*)(PduIdType, Std_ReturnType));
#endif /* TEST_CANTP */

CHECK_TYPE(&Det_ReportRuntimeError, runtime_report);
CHECK_TYPE(&trace_runtime_error, runtime_report);
CHECK_TYPE(&CanSM_ControllerModeIndication,
           void (*)(uint8, Can_ControllerStateType));
CHECK_TYPE(&CanIf_RxIndication, can_indication);
CHECK_TYPE(&LSduR_CanIfRxIndication, rx_indication);
CHECK_TYPE(&PduR_LSduRRxIndication, rx_indication);
_Static_assert(COM_UNINIT == 0, "Reset must select COM_UNINIT");
CHECK_TYPE(&Com_GetStatus, Com_StatusType (*)(void));
CHECK_TYPE(&Com_IpduGroupStart, void (*)(uint16, boolean));
CHECK_TYPE(&Com_IpduGroupStop, void (*)(uint16));
CHECK_TYPE(&Com_EnableReceptionDM, void (*)(uint16));
CHECK_TYPE(&Com_DisableReceptionDM, void (*)(uint16));
CHECK_TYPE(&Com_MainFunctionRx_Host, void (*)(void));
CHECK_TYPE(&Com_RxIndication, rx_indication);
CHECK_TYPE(&Com_ReceiveSignal, uint8 (*)(uint16, void *));
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
CHECK_TYPE(&Com_ReceiveSignalGroupArray,
           uint8 (*)(Com_SignalGroupIdType, uint8 *));
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
CHECK_TYPE(&Com_ReceiveSignalGroup, uint8 (*)(Com_SignalGroupIdType));
CHECK_TYPE(&Com_ReceiveDynSignal,
           uint8 (*)(Com_SignalIdType, void *, uint32 *));

#if (COM_META_DATA_SUPPORT) == STD_ON
CHECK_TYPE(&Com_ReceiveSignalWithMetaData,
           uint8 (*)(Com_SignalIdType, void *, uint8 *));
CHECK_TYPE(&Com_ReceiveDynSignalWithMetaData,
           uint8 (*)(Com_SignalIdType, void *, uint32 *, uint8 *));
CHECK_TYPE(&Com_ReceiveSignalGroupWithMetaData,
           uint8 (*)(Com_SignalGroupIdType, uint8 *));
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
CHECK_TYPE(&Com_ReceiveSignalGroupArrayWithMetaData,
           uint8 (*)(Com_SignalGroupIdType, uint8 *, uint8 *));
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

/* Renaming calls in separate translation units must preserve the ABI. */
CHECK_TYPE(&trace_canif, can_indication);
CHECK_TYPE(&trace_lsdur, rx_indication);
CHECK_TYPE(&trace_pdur, rx_indication);
CHECK_TYPE(&trace_com, rx_indication);

CHECK_TYPE(&CanIf_RxPdus[0], const CanIf_RxPduConfigType *);
CHECK_TYPE(&LSduR_RxDestinationCount, const uint32 *);
CHECK_TYPE(&PduR_RxDestinationCount, const uint32 *);
#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
CHECK_TYPE(&LSduR_TpRxDestinations[0], const PduIdType *);
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
CHECK_TYPE(&LSduR_TpTxDestinations[0], const PduIdType *);
CHECK_TYPE(&LSduR_TpTxConfirmations[0], const PduIdType *);
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
#if defined(PDUR_TP_RX_ROUTE_COUNT) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
CHECK_TYPE(&PduR_TpRxRoutes[0], const PduR_TpRxRouteType *);
#endif /* TP Rx routes */
#if defined(PDUR_TP_TX_ROUTE_COUNT) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
CHECK_TYPE(&PduR_TpTxRoutes[0], const PduR_TpTxRouteType *);
CHECK_TYPE(&PduR_TpTxConfirmations[0], const PduIdType *);
#endif /* TP Tx routes */
#if (LSDUR_RX_ROUTE_COUNT) > 0u
CHECK_TYPE(&LSduR_RxDestinations[0], const PduIdType *);
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */
#if (PDUR_RX_ROUTE_COUNT) > 0u
CHECK_TYPE(&PduR_RxDestinations[0], const PduIdType *);
#endif /* (PDUR_RX_ROUTE_COUNT) > 0u */
CHECK_TYPE(((Com_IPduConfigType){ 0 }).Length, PduLengthType);
CHECK_TYPE(((Com_IPduConfigType){ 0 }).FirstRef, uint32);
CHECK_TYPE(((Com_IPduConfigType){ 0 }).SignalCount, uint32);
CHECK_TYPE(&Com_RxIPduCount, const uint32 *);
CHECK_TYPE(&Com_RxSignalCount, const uint32 *);
CHECK_TYPE(&Com_RxIPdus, const Com_RxIPduConfigType (*)[COM_RX_IPDU_COUNT]);
CHECK_TYPE(&Com_RxSignalRefs, const Com_SignalIdType (*)[COM_RX_SIGNAL_COUNT]);
CHECK_TYPE(&Com_RxSignalConfigs,
           const Com_SignalConfigType (*)[COM_RX_SIGNAL_COUNT]);

CHECK_TYPE(&Can_Write,
           Std_ReturnType (*)(Can_HwHandleType, const Can_PduType *));

#if (CANIF_TX_PDU_COUNT) > 0u
/** @brief Direct 1:1 request shared by the routers and CanIf. */
typedef Std_ReturnType (*transmit)(PduIdType, const PduInfoType *);

/** @brief Upper layers receive the result along with the local handle. */
typedef void (*confirmation)(PduIdType, Std_ReturnType);

CHECK_TYPE(&CanIf_Transmit, transmit);
CHECK_TYPE(&CanIf_TxConfirmation, void (*)(PduIdType));
CHECK_TYPE(&LSduR_CanIfTxConfirmation, confirmation);
#if (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
CHECK_TYPE(&CanIf_TriggerTransmit,
           Std_ReturnType (*)(PduIdType, PduInfoType *));
#endif /* (CANIF_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
CHECK_TYPE(&CanIf_TxPdus[0], const CanIf_TxPduConfigType *);
#if (LSDUR_TX_ROUTE_COUNT) > 0u
CHECK_TYPE(&LSduR_PduRTransmit, transmit);
#if (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
CHECK_TYPE(&LSduR_CanIfTriggerTransmit,
           Std_ReturnType (*)(PduIdType, PduInfoType *));
#endif /* (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
CHECK_TYPE(&LSduR_TxDestinations[0], const PduIdType *);
CHECK_TYPE(&LSduR_TxConfirmations[0], const PduIdType *);
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */
#if (PDUR_TX_ROUTE_COUNT) > 0u
CHECK_TYPE(&PduR_LSduRTxConfirmation, confirmation);
#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
CHECK_TYPE(&PduR_LSduRTriggerTransmit,
           Std_ReturnType (*)(PduIdType, PduInfoType *));
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
CHECK_TYPE(&PduR_TxDestinations[0], const PduIdType *);
CHECK_TYPE(&PduR_TxConfirmations[0], const PduIdType *);
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
#endif /* (CANIF_TX_PDU_COUNT) > 0u */

#if (COM_TX_IPDU_COUNT) > 0u
CHECK_TYPE(&Com_InvalidateSignal, uint8 (*)(Com_SignalIdType));
CHECK_TYPE(&Com_SendSignalGroup, uint8 (*)(Com_SignalGroupIdType));
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
CHECK_TYPE(&Com_SendSignalGroupArray,
           uint8 (*)(Com_SignalGroupIdType, const uint8 *));
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
CHECK_TYPE(&Com_InvalidateSignalGroup, uint8 (*)(Com_SignalGroupIdType));
CHECK_TYPE(&Com_SendSignal, uint8 (*)(Com_SignalIdType, const void *));
CHECK_TYPE(&Com_SendDynSignal,
           uint8 (*)(Com_SignalIdType, const void *, uint32));
CHECK_TYPE(&Com_MainFunctionTx_Host, void (*)(void));
CHECK_TYPE(&PduR_ComTransmit, transmit);
CHECK_TYPE(&Com_TxConfirmation, confirmation);
CHECK_TYPE(&Com_TriggerIPDUSend, Std_ReturnType (*)(PduIdType));
#if (COM_META_DATA_SUPPORT) == STD_ON
CHECK_TYPE(&Com_SendSignalWithMetaData,
           uint8 (*)(Com_SignalIdType, const void *, const uint8 *));
CHECK_TYPE(&Com_SendDynSignalWithMetaData,
           uint8 (*)(Com_SignalIdType, const void *, uint32, const uint8 *));
CHECK_TYPE(&Com_SendSignalGroupWithMetaData,
           uint8 (*)(Com_SignalGroupIdType, const uint8 *));
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
CHECK_TYPE(&Com_SendSignalGroupArrayWithMetaData,
           uint8 (*)(Com_SignalGroupIdType, const uint8 *, const uint8 *));
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
CHECK_TYPE(&Com_TriggerIPDUSendWithMetaData,
           Std_ReturnType (*)(PduIdType, const uint8 *));
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
CHECK_TYPE(&Com_TriggerTransmit, Std_ReturnType (*)(PduIdType, PduInfoType *));

#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
CHECK_TYPE(Com_TxAckCallbacks[0], void (*)(uint16));
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
CHECK_TYPE(Com_TxTimeoutCallbacks[0], void (*)(uint16));
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
CHECK_TYPE(&Com_SwitchIpduTxMode, void (*)(PduIdType, boolean));
CHECK_TYPE(&Com_TxIPdus, const Com_TxIPduConfigType (*)[COM_TX_IPDU_COUNT]);
CHECK_TYPE(((Com_TxIPduConfigType){ 0 }).UnusedAreasDefault, uint32);
CHECK_TYPE(((Com_TxSignalConfigType){ 0 }).TimeoutTicks, uint32);
CHECK_TYPE(((Com_TxSignalConfigType){ 0 }).TransferProperty,
           Com_TransferPropertyType);
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
CHECK_TYPE(((Com_TxSignalConfigType){ 0 }).GroupTransferProperty,
           Com_GroupSignalTransferPropertyType);
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
CHECK_TYPE(&Com_TxSignalRefs, const Com_SignalIdType (*)[COM_TX_SIGNAL_COUNT]);
CHECK_TYPE(&Com_TxSignalConfigs,
           const Com_TxSignalConfigType (*)[COM_TX_SIGNAL_COUNT]);
#endif /* (COM_TX_IPDU_COUNT) > 0u */
