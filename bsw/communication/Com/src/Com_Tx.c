/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file Com_Tx.c
 * @brief Update signals and schedule event-driven and cyclic I-PDUs.
 */

#include "Com.h"
#include "SchM_Com.h"
#include "Com_Cfg.h"

#if (COM_TX_IPDU_COUNT) > 0u
#if (COM_TX_TP_COUNT) > 0
#include "Det.h"
#endif /* (COM_TX_TP_COUNT) > 0 */
#include "Com_Config.h"
#include "Com_Internal.h"
#if (COM_META_DATA_SUPPORT) == STD_ON
#include "Com_MetaData.h"
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#include "Com_TxConfig.h"
#include "ComStack_Types.h"
#if (COM_TX_TIMEOUT_DEM) == STD_ON
#include "Dem.h"
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#include "PduR_Com.h"
#include "Std_Types.h"

#include <string.h>

/** @name Service IDs for signal and group access checks and development reports
 * @{ */
#define COM_SID_TRIGGER_IPDU_SEND 0x17u
#if (COM_META_DATA_SUPPORT) == STD_ON
#define COM_SID_TRIGGER_IPDU_SEND_WITH_METADATA 0x28u
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
#define COM_SID_SEND_SIGNAL             0x0Au
#define COM_SID_SEND_SIGNAL_GROUP       0x0Du
#define COM_SID_INVALIDATE_SIGNAL_GROUP 0x1Bu
#define COM_SID_SEND_DYN_SIGNAL         0x21u
/* Group access checks also distinguish array writes when the API is off. */
#if ((COM_TX_SIGNAL_GROUP_COUNT) > 0u) || \
    ((COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON)
#define COM_SID_SEND_SIGNAL_GROUP_ARRAY 0x23u
#endif /* Tx signal groups or signal group array API */
#if (COM_DEV_ERROR_DETECT) == STD_ON
#define COM_SID_INVALIDATE_SIGNAL 0x10u
#if (COM_TX_TP_COUNT) > 0
#define COM_SID_TP_TX_CONFIRMATION 0x48u
#define COM_SID_COPY_TX_DATA       0x43u
#endif /* (COM_TX_TP_COUNT) > 0 */
#define COM_SID_TX_CONFIRMATION  0x40u
#define COM_SID_TRIGGER_TRANSMIT 0x41u
#endif /* (COM_DEV_ERROR_DETECT) == STD_ON */
/** @} */

#if (COM_TX_TP_COUNT) > 0
#define COM_SID_MAIN_TX 0x19u
#endif /* (COM_TX_TP_COUNT) > 0 */

/** @brief One entry in the non-reentrant Tx tick's dispatch order. */
typedef struct
{
    PduIdType Id; /**< Local Tx I-PDU handle. */
#if (COM_TX_CALLOUT_COUNT) > 0
    Com_TxRequestType Sources; /**< Sources before dispatch hooks run. */
#endif                         /* (COM_TX_CALLOUT_COUNT) > 0 */
    PduLengthType Length;      /**< Logical bytes before any frame padding. */
} Com_TxDispatchType;

#if COM_HAS_TX_METADATA
/** @brief Storage for one frame ID or transport address. */
typedef struct
{
    Com_MetaDataValueType Pending;   /**< Last explicit address override. */
    Com_MetaDataValueType Scheduled; /**< Frozen address lent to PduR. */
    boolean Temporary; /**< Pending explicit request overrides persistence. */
    boolean Frozen;    /**< Scheduled already contains this tick's override. */
} Com_TxMetaDataType;
#endif /* COM_HAS_TX_METADATA */

/* MISRA C:2025 R8.9 deviation. File scope maps the non-reentrant Tx tick's
 * scratch storage outside the function (SWS_MemMap_00023). Each tick builds
 * a fresh batch prefix and replaces every enabled timeout flag. */
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static Com_TxDispatchType Com_TxBatch[COM_TX_IPDU_COUNT];

/* Index payloads by handle, never by position in the next dispatch batch.
 * The 64-byte stride preserves each supported alignment (SWS_Com_00951). */
#if (COM_TX_RETAINED_COUNT) > 0u
static _Alignas(8) uint8 Com_TxFrames[COM_TX_IPDU_COUNT][COM_MAX_IPDU_LENGTH];
#else
static uint8 Com_TxFrames[COM_TX_IPDU_COUNT][COM_MAX_IPDU_LENGTH];
#endif /* (COM_TX_RETAINED_COUNT) > 0u */

#if (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/* The serial tick lends one static batch entry only while PduR runs.
 * TxIPdu protects the binding. Independent pulls use live storage. */
static const Com_TxDispatchType *Com_ActivePull;
#if (COM_HAS_TX_METADATA) && ((COM_TX_CALLOUT_COUNT) > 0)
/* Persistent ID paired with the dispatched bytes, before any override. */
static Com_MetaDataValueType Com_PullId;
#endif /* Tx metadata and callouts */
#endif /* (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

#if COM_HAS_TX_METADATA
/* TxIPdu freezes the override before callbacks. The router borrows the
 * scheduled ID outside the area until return. Cancellation
 * invalidates the request masks, so stale bytes cannot select an ID. */
static Com_TxMetaDataType Com_TxMetaData[COM_TX_METADATA_COUNT];
#endif /* COM_HAS_TX_METADATA */

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Snapshot one expiry per I-PDU for dispatch outside TxIPdu. */
#define COM_TX_HAS_TIMEOUT_NOTICES \
    (((COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u) || ((COM_TX_TIMEOUT_DEM) == STD_ON))
#if COM_TX_HAS_TIMEOUT_NOTICES
#define COM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */

static boolean Com_TxExpired[COM_TX_IPDU_COUNT];

#define COM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* COM_TX_HAS_TIMEOUT_NOTICES */

#define COM_START_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */

/* Report the first error at the service boundary, before accessing data. */
static uint8 Com_TxSignalError(Com_SignalIdType id)
{
    if (Com_GetStatus() != COM_INIT) {
        return COM_E_UNINIT;
    }
    /* The upper bound can be one past the largest 16-bit handle. */
    const uint32 handle = id;
    if ((handle < (COM_RX_SIGNAL_COUNT)) ||
        (handle >= ((COM_RX_SIGNAL_COUNT) + (COM_TX_SIGNAL_COUNT)))) {
        return COM_E_PARAM;
    }
#if (COM_TX_SIGNAL_GROUP_COUNT) > (COM_TX_SHADOW_COUNT)
    /* Array members have no individual application access (SWS_Com_00843). */
    if (Com_TxGroupOf[Com_TxSignalIndex(id)] > (COM_TX_SHADOW_COUNT)) {
        return COM_E_PARAM;
    }
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > (COM_TX_SHADOW_COUNT) */
    return 0u;
}

#if (COM_META_DATA_SUPPORT) == STD_ON
/* Use the validated signal owner for both individual and group writes.
 * A plain write need not provide an ID, even on a metadata route. */
static uint8 Com_TxIdError(uint8 service, uint32 index, const uint8 *metaData)
{
    uint8 error = 0u;
    switch (service) {
    case COM_SID_TX_SIGNAL_METADATA:
    case COM_SID_TX_DYN_METADATA:
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
    case COM_SID_TX_GROUP_METADATA:
#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
    case COM_SID_TX_ARRAY_METADATA:
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
        if (metaData == NULL_PTR) {
            error = COM_E_PARAM_POINTER;
        } else if (Com_TxIPdus[Com_TxOwners[index]].MetaData == NULL_PTR) {
            error = COM_E_PARAM;
        } else {
            /* The caller lends the configured address until return. */
        }
        break;
    default:
        /* Ordinary updates retain the current selection. */
        break;
    }
    return error;
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

#if COM_HAS_TX_METADATA
/* Frame IDs occupy four bytes. TP callers lend only the address tuple. */
static PduLengthType Com_TxMetaBytes(PduIdType id)
{
#if (COM_TX_TP_COUNT) > 0
    if (Com_TxIPdus[id].Layout.Type == COM_TP) {
        return Com_TxIPdus[id].TpAddressLength;
    }
#else
    (void)id;
#endif /* (COM_TX_TP_COUNT) > 0 */
    return sizeof(uint32);
}

/* Call only after validating the route, while holding TxIPdu. */
static void Com_StoreTxId(uint32 index, const uint8 *metaData)
{
    const Com_MetaDataConfigType *item =
        Com_TxIPdus[Com_TxOwners[index]].MetaData;
    Com_MetaDataValueType *id = &Com_TxIds[item->Slot];
    Com_CopyArray(id->Bytes, metaData, Com_TxMetaBytes(Com_TxOwners[index]));
}
#endif /* COM_HAS_TX_METADATA */

/**
 * @brief Borrow the active bytes of a packed Tx array under TxIPdu.
 * @param[in] image Non-null committed image or group shadow.
 * @param[in] field Non-null, validated byte array in this image.
 * @return Array view valid until the image is next written.
 */
static Com_ArrayValueType Com_TxArray(const Com_ImageType *image,
                                      const Com_SignalConfigType *field)
{
    const uint32 start = Com_StartByte(field);
    const Com_ArrayValueType value = { &image->Data[start],
                                       (field->Type == COM_UINT8_DYN)
                                           ? (image->Length - start)
                                           : field->Array->Length };
    return value;
}

/**
 * @brief Compare against the last committed field before packing.
 * @param[in] image Non-null Com image borrowed under TxIPdu.
 * @param[in] field Validated field within the image.
 * @param[in] scalar Scalar bits, ignored for arrays.
 * @param[in] array Borrowed bytes with actual length, ignored for scalars.
 * @retval TRUE The scalar representation, array length or content changed.
 * @retval FALSE Same value, independent of metadata and padding.
 * @see SWS_Com_00734, SWS_Com_00768
 */
static boolean Com_TxFieldChanged(const Com_ImageType *image,
                                  const Com_SignalConfigType *field,
                                  Com_SignalValueType scalar,
                                  Com_ArrayValueType array)
{
    if (field->Array == NULL_PTR) {
        return Com_UnpackSignal(field, image->Data) != scalar;
    }
    return !Com_ArraysEqual(Com_TxArray(image, field), array);
}

/* Invalidation follows the same update path as a write (SWS_Com_00099).
 * Both inputs are already in the representation used by the packer. */
static uint8 Com_StoreTxSignal(uint32 index, Com_SignalValueType value,
                               Com_ArrayValueType array, const uint8 *metaData)
{
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    Com_TxBufferType *buffer = &Com_TxBuffers[Com_TxOwners[index]];

    SchM_Enter_Com_TxIPdu();
#if (COM_TX_SHADOW_COUNT) > 0u
    const uint16 group = Com_TxGroupOf[index];
    if (group != 0u) {
        Com_WriteField(&Com_TxShadows[group - 1u], &signal->Layout, value,
                       array);
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
        if (metaData != NULL_PTR) {
            /* The validated route has a nonzero staging slot. */
            const uint16 slot = Com_TxShadowSlots[group - 1u];
            Com_TxShadowIdType *shadow = &Com_TxShadowIds[slot - 1u];
            Com_CopyArray(shadow->Id.Bytes, metaData,
                          Com_TxMetaBytes(Com_TxOwners[index]));
            shadow->Staged = TRUE;
        }
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */
#if (COM_IPDU_GROUP_COUNT) > 0u
        const uint8 status =
            Com_TxActive(buffer) ? E_OK : COM_SERVICE_NOT_AVAILABLE;
#else
        const uint8 status = E_OK;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
        SchM_Exit_Com_TxIPdu();
        return status;
    }
#endif /* (COM_TX_SHADOW_COUNT) > 0u */
    const boolean changed =
        Com_TxOnChange(signal->TransferProperty) &&
        Com_TxFieldChanged(&buffer->Image, &signal->Layout, value, array);
    Com_WriteField(&buffer->Image, &signal->Layout, value, array);
#if COM_HAS_TX_METADATA
    if (metaData != NULL_PTR) {
        Com_StoreTxId(index, metaData);
    }
#else
    (void)metaData;
#endif /* COM_HAS_TX_METADATA */
    Com_UpdateCondition(index, &buffer->Image);
    const uint8 status = Com_RequestTx(index, changed);
    SchM_Exit_Com_TxIPdu();
    return status;
}

static uint8 Com_UpdateSignal(Com_SignalIdType id, const void *data,
                              uint32 length, uint8 service,
                              const uint8 *metaData)
{
    const uint8 error = Com_TxSignalError(id);
    if (error != 0u) {
        COM_STOP_OR_RETURN(service, error, COM_SERVICE_NOT_AVAILABLE);
    }
    const uint32 index = Com_TxSignalIndex(id);
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
#if (COM_META_DATA_SUPPORT) == STD_ON
    const boolean dynamic = (service == COM_SID_SEND_DYN_SIGNAL) ||
                            (service == COM_SID_TX_DYN_METADATA);
#else
    const boolean dynamic = service == COM_SID_SEND_DYN_SIGNAL;
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    if (data == NULL_PTR) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER,
                           COM_SERVICE_NOT_AVAILABLE);
    }
    if ((signal->Layout.Type == COM_UINT8_DYN) != dynamic) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    const uint8 idError = Com_TxIdError(service, index, metaData);
    if (idError != 0u) {
        COM_STOP_OR_RETURN(service, idError, COM_SERVICE_NOT_AVAILABLE);
    }
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    /* MISRA C:2025 R11.5 deviation. The generic signal API lends a
     * configured object until return. Only its uint8 character view
     * crosses this boundary. Decode scalars in aligned local storage. */
    const uint8 *bytes = data;
    Com_ArrayValueType array = { NULL_PTR, 0u };
    Com_SignalValueType value;
    switch (signal->Layout.Type) {
    case COM_UINT8_DYN:
        if (length > signal->Layout.Array->Length) {
            return E_NOT_OK;
        }
        array.Data = bytes;
        array.Length = length;
        value = 0u;
        break;
    case COM_UINT8_N:
        array.Data = bytes;
        array.Length = signal->Layout.Array->Length;
        value = 0u; /* Copy the borrowed bytes under TxIPdu below. */
        break;
    case COM_FLOAT32:
    case COM_FLOAT64:
        value = Com_LoadFloatBits(signal->Layout.Type, bytes);
        break;
    case COM_BOOLEAN: {
        boolean sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        const uint8 bit = sample ? 1u : 0u;
        value = bit;
        break;
    }
    case COM_UINT8:
        value = *bytes;
        break;
    case COM_UINT16: {
        uint16 sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        value = sample;
        break;
    }
    case COM_UINT32: {
        uint32 sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        value = sample;
        break;
    }
    case COM_UINT64:
        Com_CopyObjectBytes((uint8 *)&value, bytes, sizeof(value));
        break;
    case COM_SINT8: {
        sint8 sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        value = (Com_SignalValueType)sample;
        break;
    }
    case COM_SINT16: {
        sint16 sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        value = (Com_SignalValueType)sample;
        break;
    }
    case COM_SINT32: {
        sint32 sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        value = (Com_SignalValueType)sample;
        break;
    }
    case COM_SINT64: {
        sint64 sample;
        Com_CopyObjectBytes((uint8 *)&sample, bytes, sizeof(sample));
        value = (Com_SignalValueType)sample;
        break;
    }
    default:
        return COM_SERVICE_NOT_AVAILABLE;
    }

    /* The host rejects out-of-range values before changing the image. */
    if ((signal->Layout.Array == NULL_PTR) &&
        !Com_ValueFits(&signal->Layout, value)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
    }

    return Com_StoreTxSignal(index, value, array, metaData);
}

uint8 Com_SendSignal(Com_SignalIdType SignalId, const void *SignalDataPtr)
{
    return Com_UpdateSignal(SignalId, SignalDataPtr, 0u, COM_SID_SEND_SIGNAL,
                            NULL_PTR);
}

uint8 Com_SendDynSignal(Com_SignalIdType SignalId, const void *SignalDataPtr,
                        uint32 Length)
{
    return Com_UpdateSignal(SignalId, SignalDataPtr, Length,
                            COM_SID_SEND_DYN_SIGNAL, NULL_PTR);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
uint8 Com_SendSignalWithMetaData(Com_SignalIdType SignalId,
                                 const void *SignalDataPtr,
                                 const uint8 *MetaDataPtr)
{
    return Com_UpdateSignal(SignalId, SignalDataPtr, 0u,
                            COM_SID_TX_SIGNAL_METADATA, MetaDataPtr);
}

uint8 Com_SendDynSignalWithMetaData(Com_SignalIdType SignalId,
                                    const void *SignalDataPtr, uint32 Length,
                                    const uint8 *MetaDataPtr)
{
    return Com_UpdateSignal(SignalId, SignalDataPtr, Length,
                            COM_SID_TX_DYN_METADATA, MetaDataPtr);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

uint8 Com_InvalidateSignal(Com_SignalIdType SignalId)
{
    const uint8 error = Com_TxSignalError(SignalId);
    if (error != 0u) {
        COM_STOP_OR_RETURN(COM_SID_INVALIDATE_SIGNAL, error,
                           COM_SERVICE_NOT_AVAILABLE);
    }
    const uint32 index = Com_TxSignalIndex(SignalId);
    const Com_TxSignalConfigType *signal = &Com_TxSignalConfigs[index];
    if (!signal->HasInvalidValue) {
        return COM_SERVICE_NOT_AVAILABLE;
    }
    return Com_StoreTxSignal(index, signal->InvalidValue,
                             (signal->Layout.Array != NULL_PTR)
                                 ? signal->Layout.Array->Invalid
                                 : (Com_ArrayValueType){ NULL_PTR, 0u },
                             NULL_PTR);
}

#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
/**
 * @brief Compare only serialized member bits before copying the whole span.
 * @param[in] image Non-null committed image borrowed under TxIPdu.
 * @param[in] group Validated fixed array group within the image.
 * @param[in] data Caller-owned bytes covering the group, including gaps.
 * @retval TRUE At least one contributing member changed.
 * @retval FALSE Only padding or excluded members may differ.
 * @see SWS_Com_00846, SWS_Com_00847, SWS_Com_00743
 */
static boolean Com_TxArrayGroupChanged(const Com_ImageType *image,
                                       const Com_SignalGroupConfigType *group,
                                       const uint8 *data)
{
    for (uint32 i = 0u; i < group->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[group->FirstRef + i]);
        const Com_TxSignalConfigType *member = &Com_TxSignalConfigs[index];
        if (member->GroupTransferProperty == COM_GROUP_PENDING) {
            continue;
        }
        const Com_SignalConfigType *field = &member->Layout;
        if (field->Array != NULL_PTR) {
            const uint32 offset = Com_StartByte(field) - group->ArrayStart;
            if (memcmp(&image->Data[Com_StartByte(field)], &data[offset],
                       field->Array->Length) != 0) {
                return TRUE;
            }
        } else {
            for (uint32 bit = 0u; bit < field->BitSize; ++bit) {
                const uint32 position = Com_BitPosition(field, bit);
                const uint32 byte = position / 8u;
                const uint8 mask = Com_BitMask(position);
                if ((image->Data[byte] & mask) !=
                    (data[byte - group->ArrayStart] & mask)) {
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */

#if (COM_TX_SHADOW_COUNT) > 0u
/**
 * @brief Commit one shadow member without overwriting interleaved fields.
 * @param[in,out] image Non-null committed image borrowed under TxIPdu.
 * @param[in] shadow Non-null shadow borrowed under the same lock.
 * @param[in] signal Validated member in both images.
 * @param[in] compare TRUE if this member can still trigger the group.
 * @retval TRUE Comparison requested and the member changed.
 * @retval FALSE Comparison skipped or the member was unchanged.
 * @see SWS_Com_00050, SWS_Com_00742, SWS_Com_00743
 */
static boolean Com_CommitMember(Com_ImageType *image,
                                const Com_ImageType *shadow,
                                const Com_SignalConfigType *signal,
                                boolean compare)
{
    const Com_SignalValueType scalar =
        (signal->Array == NULL_PTR) ? Com_UnpackSignal(signal, shadow->Data)
                                    : 0u;
    const Com_ArrayValueType value = (signal->Array == NULL_PTR)
                                         ? (Com_ArrayValueType){ NULL_PTR, 0u }
                                         : Com_TxArray(shadow, signal);
    const boolean changed =
        compare && Com_TxFieldChanged(image, signal, scalar, value);
    Com_WriteField(image, signal, scalar, value);
    return changed;
}
#endif /* (COM_TX_SHADOW_COUNT) > 0u */

static uint8 Com_CommitTxGroup(Com_SignalGroupIdType id, uint8 service,
                               const uint8 *data, const uint8 *metaData)
{
#if ((COM_TX_SIGNAL_GROUP_COUNT) > 0u) || ((COM_DEV_ERROR_DETECT) == STD_ON)
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(service, COM_E_UNINIT, COM_SERVICE_NOT_AVAILABLE);
    }
#endif /* Tx signal groups or DET */
#if (COM_TX_SIGNAL_GROUP_COUNT) > 0u
    const uint32 firstTx = COM_RX_SIGNAL_GROUP_COUNT;
    if ((id < firstTx) || (id >= (firstTx + (COM_TX_SIGNAL_GROUP_COUNT)))) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
    }
    const uint32 index = id - firstTx;
    const Com_SignalGroupConfigType *group = &Com_TxSignalGroups[index];
    const boolean arrayAccess = group->ArrayLength != 0u;
#if ((COM_META_DATA_SUPPORT) == STD_ON) && \
    ((COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON)
    const boolean arrayCall = (service == COM_SID_SEND_SIGNAL_GROUP_ARRAY) ||
                              (service == COM_SID_TX_ARRAY_METADATA);
#else
    const boolean arrayCall = service == COM_SID_SEND_SIGNAL_GROUP_ARRAY;
#endif /* Metadata and array API */
    if ((service != COM_SID_INVALIDATE_SIGNAL_GROUP) &&
        (arrayCall != arrayAccess)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
    }
    if (arrayCall && (data == NULL_PTR)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER,
                           COM_SERVICE_NOT_AVAILABLE);
    }
    const Com_SignalIdType *members = &Com_TxSignalRefs[group->FirstRef];
    const uint32 first = Com_TxSignalIndex(members[0]);
#if (COM_META_DATA_SUPPORT) == STD_ON
    const uint8 idError = Com_TxIdError(service, first, metaData);
    if (idError != 0u) {
        COM_STOP_OR_RETURN(service, idError, COM_SERVICE_NOT_AVAILABLE);
    }
#else
    (void)metaData;
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */
    Com_TxBufferType *buffer = &Com_TxBuffers[Com_TxOwners[first]];
    Com_ImageType *target = &buffer->Image;
#if (COM_TX_SHADOW_COUNT) > 0u
    if (!arrayAccess) {
        target = &Com_TxShadows[index];
    }
#endif /* (COM_TX_SHADOW_COUNT) > 0u */

    const boolean compare =
        Com_TxOnChange(Com_TxSignalConfigs[first].TransferProperty);
    boolean changed = FALSE;
    SchM_Enter_Com_TxIPdu();
    if (arrayAccess && (data != NULL_PTR)) {
        changed = compare && Com_TxArrayGroupChanged(target, group, data);
        /* Include all padding, without repacking fields (SWS_Com_00846). */
        (void)memcpy(&target->Data[group->ArrayStart], data,
                     group->ArrayLength);
    } else if (service == COM_SID_INVALIDATE_SIGNAL_GROUP) {
        boolean invalidated = FALSE;
        for (uint32 i = 0u; i < group->SignalCount; ++i) {
            const Com_TxSignalConfigType *member =
                &Com_TxSignalConfigs[Com_TxSignalIndex(members[i])];
            if (member->HasInvalidValue) {
                const Com_ArrayConfigType *array = member->Layout.Array;
                const Com_ArrayValueType value =
                    (array != NULL_PTR) ? array->Invalid
                                        : (Com_ArrayValueType){ NULL_PTR, 0u };
                /* A shadow is compared when committed below. Array groups
                 * invalidate their members directly in the live image. */
                if (arrayAccess && compare && !changed &&
                    (member->GroupTransferProperty != COM_GROUP_PENDING)) {
                    changed = Com_TxFieldChanged(target, &member->Layout,
                                                 member->InvalidValue, value);
                }
                Com_WriteField(target, &member->Layout, member->InvalidValue,
                               value);
                invalidated = TRUE;
            }
        }
        if (!invalidated) {
            SchM_Exit_Com_TxIPdu();
            return COM_SERVICE_NOT_AVAILABLE;
        }
    } else {
        /* A regular group send commits the existing shadow values. */
    }
#if (COM_TX_SHADOW_COUNT) > 0u
    if (!arrayAccess) {
#if (COM_TX_METADATA_SHADOW_COUNT) > 0
        /* A rejected invalidation returned above without consuming the ID. */
        const uint16 slot = Com_TxShadowSlots[index];
        if (slot != 0u) {
            Com_TxShadowIdType *shadow = &Com_TxShadowIds[slot - 1u];
            if (shadow->Staged && (metaData == NULL_PTR)) {
                Com_StoreTxId(first, shadow->Id.Bytes);
            }
            shadow->Staged = FALSE;
        }
#endif /* (COM_TX_METADATA_SHADOW_COUNT) > 0 */
        for (uint32 i = 0u; i < group->SignalCount; ++i) {
            const Com_TxSignalConfigType *member =
                &Com_TxSignalConfigs[Com_TxSignalIndex(members[i])];
            const boolean selected =
                compare && !changed &&
                (member->GroupTransferProperty != COM_GROUP_PENDING);
            if (Com_CommitMember(&buffer->Image, target, &member->Layout,
                                 selected)) {
                changed = TRUE;
            }
        }
    }
#endif /* (COM_TX_SHADOW_COUNT) > 0u */
#if COM_HAS_TX_METADATA
    if (metaData != NULL_PTR) {
        Com_StoreTxId(first, metaData);
    }
#endif /* COM_HAS_TX_METADATA */
    for (uint32 i = 0u; i < group->SignalCount; ++i) {
        Com_UpdateCondition(Com_TxSignalIndex(members[i]), &buffer->Image);
    }
    const uint8 status = Com_RequestTx(first, changed);
    SchM_Exit_Com_TxIPdu();
    return status;
#else
    (void)data;
    (void)metaData;
    (void)id;
    (void)service;
    COM_STOP_OR_RETURN(service, COM_E_PARAM, COM_SERVICE_NOT_AVAILABLE);
#endif /* (COM_TX_SIGNAL_GROUP_COUNT) > 0u */
}

uint8 Com_SendSignalGroup(Com_SignalGroupIdType SignalGroupId)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_SEND_SIGNAL_GROUP, NULL_PTR,
                             NULL_PTR);
}

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
uint8 Com_SendSignalGroupArray(Com_SignalGroupIdType SignalGroupId,
                               const uint8 *SignalGroupArrayPtr)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_SEND_SIGNAL_GROUP_ARRAY,
                             SignalGroupArrayPtr, NULL_PTR);
}
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */

#if (COM_META_DATA_SUPPORT) == STD_ON
uint8 Com_SendSignalGroupWithMetaData(Com_SignalGroupIdType SignalGroupId,
                                      const uint8 *MetaDataPtr)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_TX_GROUP_METADATA, NULL_PTR,
                             MetaDataPtr);
}

#if (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON
uint8 Com_SendSignalGroupArrayWithMetaData(Com_SignalGroupIdType SignalGroupId,
                                           const uint8 *SignalGroupArrayPtr,
                                           const uint8 *MetaDataPtr)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_TX_ARRAY_METADATA,
                             SignalGroupArrayPtr, MetaDataPtr);
}
#endif /* (COM_ENABLE_SIGNAL_GROUP_ARRAY_API) == STD_ON */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

uint8 Com_InvalidateSignalGroup(Com_SignalGroupIdType SignalGroupId)
{
    return Com_CommitTxGroup(SignalGroupId, COM_SID_INVALIDATE_SIGNAL_GROUP,
                             NULL_PTR, NULL_PTR);
}

/**
 * @brief Queue one explicit send independently of the selected mode.
 * @param[in] txPduId Local Tx I-PDU handle, validated before table access.
 * @param[in] service Calling service ID for error reporting.
 * @param[in] metaData Caller-owned address borrowed until return, or
 *                     NULL_PTR for the plain service. A configured route
 *                     reads a CAN_ID_32 or the configured TP address.
 * @retval E_OK Request queued or merged.
 * @retval E_NOT_OK Invalid input, stopped I-PDU or callout veto.
 * @see SWS_Com_00861, SWS_Com_00862, SWS_Com_00887, SWS_Com_00492
 */
static Std_ReturnType Com_QueueExplicitTx(PduIdType txPduId, uint8 service,
                                          const uint8 *metaData)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(service, COM_E_UNINIT, E_NOT_OK);
    }
    if (txPduId >= (COM_TX_IPDU_COUNT)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM, E_NOT_OK);
    }
#if (COM_META_DATA_SUPPORT) == STD_ON
    if ((service == COM_SID_TRIGGER_IPDU_SEND_WITH_METADATA) &&
        (metaData == NULL_PTR)) {
        COM_STOP_OR_RETURN(service, COM_E_PARAM_POINTER, E_NOT_OK);
    }
#else
    (void)metaData;
#if (COM_DEV_ERROR_DETECT) == STD_OFF
    (void)service;
#endif /* (COM_DEV_ERROR_DETECT) == STD_OFF */
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

    Com_TxBufferType *buffer = &Com_TxBuffers[txPduId];
    SchM_Enter_Com_TxIPdu();
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (!Com_TxActive(buffer)) {
        SchM_Exit_Com_TxIPdu();
        return E_NOT_OK;
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if COM_HAS_TX_METADATA
    const Com_MetaDataConfigType *item = Com_TxIPdus[txPduId].MetaData;
#endif /* COM_HAS_TX_METADATA */
#if (COM_TX_CALLOUT_COUNT) > 0
    const uint16 binding = Com_TxIPdus[txPduId].CalloutSlot;
    if (binding != 0u) {
        /* Only dispatch edits reach PduR. Keep this entry invocation
         * separate so a dispatch hook can request another I-PDU. */
        uint8 image[COM_TX_IMAGE_BYTES];
        Com_CopyArray(image, buffer->Image.Data, buffer->Image.Length);
        PduInfoType pdu = { image, NULL_PTR, buffer->Image.Length };
#if COM_HAS_TX_METADATA
        Com_MetaDataValueType selected;
        if (item != NULL_PTR) {
            const uint8 *source =
                (metaData == NULL_PTR) ? Com_TxIds[item->Slot].Bytes : metaData;
            Com_CopyArray(selected.Bytes, source, Com_TxMetaBytes(txPduId));
            pdu.MetaDataPtr = selected.Bytes;
        }
#endif /* COM_HAS_TX_METADATA */
        SchM_Exit_Com_TxIPdu();
        if (!Com_TxIpduCallouts[binding - 1u](txPduId, &pdu)) {
            return E_NOT_OK;
        }
        SchM_Enter_Com_TxIPdu();
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if COM_HAS_TX_METADATA
    if (item != NULL_PTR) {
        /* A plain trigger supersedes an earlier temporary selection. */
        Com_TxMetaDataType *slot = &Com_TxMetaData[item->Slot];
        slot->Temporary = metaData != NULL_PTR;
        if (slot->Temporary) {
            Com_CopyArray(slot->Pending.Bytes, metaData,
                          Com_TxMetaBytes(txPduId));
        }
    }
#endif /* COM_HAS_TX_METADATA */
    buffer->PendingRequests |= COM_TX_REQUEST_EXPLICIT;
    SchM_Exit_Com_TxIPdu();
    return E_OK;
}

Std_ReturnType Com_TriggerIPDUSend(PduIdType PduId)
{
    return Com_QueueExplicitTx(PduId, COM_SID_TRIGGER_IPDU_SEND, NULL_PTR);
}

#if (COM_META_DATA_SUPPORT) == STD_ON
Std_ReturnType Com_TriggerIPDUSendWithMetaData(PduIdType PduId,
                                               const uint8 *MetaData)
{
    return Com_QueueExplicitTx(PduId, COM_SID_TRIGGER_IPDU_SEND_WITH_METADATA,
                               MetaData);
}
#endif /* (COM_META_DATA_SUPPORT) == STD_ON */

Std_ReturnType Com_TriggerTransmit(PduIdType TxPduId, PduInfoType *PduInfoPtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(COM_SID_TRIGGER_TRANSMIT, COM_E_UNINIT, E_NOT_OK);
    }
    if (TxPduId >= (COM_TX_IPDU_COUNT)) {
        COM_STOP_OR_RETURN(COM_SID_TRIGGER_TRANSMIT, COM_E_PARAM, E_NOT_OK);
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        COM_STOP_OR_RETURN(COM_SID_TRIGGER_TRANSMIT, COM_E_PARAM_POINTER,
                           E_NOT_OK);
    }
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[TxPduId];
#if (COM_TX_TP_COUNT) > 0
    if (ipdu->Layout.Type == COM_TP) {
        COM_STOP_OR_RETURN(COM_SID_TRIGGER_TRANSMIT, COM_E_PARAM, E_NOT_OK);
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
    SchM_Enter_Com_TxIPdu();
    const Com_TxBufferType *buffer = &Com_TxBuffers[TxPduId];
#if (COM_IPDU_GROUP_COUNT) > 0u
    if (!Com_TxActive(buffer)) {
        SchM_Exit_Com_TxIPdu();
        return E_NOT_OK;
    }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
#if (COM_TX_RETAINED_COUNT) > 0u
    /* Retained routes never use routed pulls. An independent pull and a
     * direct submission must not compete for the same confirmation. */
    const uint32 held = ipdu->Retention.Slot;
    if ((held != 0u) && ((Com_TxHolds[held - 1u] != COM_COPY_IDLE) ||
                         (buffer->ScheduledRequests != COM_TX_REQUEST_NONE))) {
        SchM_Exit_Com_TxIPdu();
        return E_NOT_OK;
    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
    const uint8 *data = buffer->Image.Data;
    PduLengthType payloadBytes = buffer->Image.Length;
#if (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    const boolean routed =
        (Com_ActivePull != NULL_PTR) && (Com_ActivePull->Id == TxPduId);
    if (routed) {
        data = Com_TxFrames[TxPduId];
        payloadBytes = Com_ActivePull->Length;
    }
#endif /* (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#if (COM_TX_CALLOUT_COUNT) > 0
    uint8 snapshot[COM_MAX_IPDU_LENGTH];
    const uint16 slot = ipdu->TriggerTransmitCalloutSlot;
    if (slot != 0u) {
        /* Preserve dispatch edits without exposing the batch or live
         * storage to the hook. A temporary bus ID is never visible here. */
        Com_CopyArray(snapshot, data, payloadBytes);
        PduInfoType pdu = { snapshot, NULL_PTR, payloadBytes };
#if COM_HAS_TX_METADATA
        Com_MetaDataValueType selected;
        if (ipdu->MetaData != NULL_PTR) {
#if (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
            selected = routed ? Com_PullId : Com_TxIds[ipdu->MetaData->Slot];
#else
            selected = Com_TxIds[ipdu->MetaData->Slot];
#endif /* (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
            pdu.MetaDataPtr = selected.Bytes;
        }
#endif /* COM_HAS_TX_METADATA */
        SchM_Exit_Com_TxIPdu();
        /* The pull hook edits the copy even on a short request. Its
         * result cannot veto delivery (SWS_Com_00766, SWS_Com_00395). */
        (void)Com_TxIpduCallouts[slot - 1u](TxPduId, &pdu);
        SchM_Enter_Com_TxIPdu();
        data = snapshot;
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
    if ((payloadBytes > ipdu->Layout.Length) ||
        (PduInfoPtr->SduLength < payloadBytes)) {
        SchM_Exit_Com_TxIPdu();
        return E_NOT_OK;
    }
    /* Copy the marked image before consuming its bits (SWS_Com_00578). */
    Com_CopyArray(PduInfoPtr->SduDataPtr, data, payloadBytes);
#if (COM_TX_RETAINED_COUNT) > 0u
    if (held != 0u) {
        Com_TxHolds[held - 1u] = COM_COPY_PENDING;
    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
    if (ipdu->ClearUpdateBit == COM_CLEAR_ON_TRIGGER_TRANSMIT) {
        Com_ClearTxUpdateBits(TxPduId);
    }
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    /* An independent lower-layer pull has no Com submission. A routed
     * pull leaves acceptance and sequence ownership to PduR. */
    if (!buffer->Submitting &&
        (buffer->Sequence.InFlight == COM_TX_REQUEST_NONE)) {
        Com_TxBuffers[TxPduId].SingleInFlight = TRUE;
    }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
    SchM_Exit_Com_TxIPdu();
    PduInfoPtr->SduLength = payloadBytes;
    return E_OK;
}

#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
/**
 * @brief Notify each configured signal or group once outside TxIPdu.
 * @param[in] layout Non-null validated layout borrowed from the ECU table.
 * @see SWS_Com_00883, SWS_Com_91016
 */
static void Com_NotifyTxAck(const Com_IPduConfigType *layout)
{
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        const Com_TxNotificationType *ack =
            Com_TxSignalConfigs[index].AckNotification;
        if (ack != NULL_PTR) {
            Com_TxAckCallbacks[ack->CallbackIndex](ack->Handle);
        }
    }
}
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */

#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
/* Notify every bound signal, including PENDING fields (SWS_Com_00304).
 * The user may write signals while handling the timeout. */
static void Com_NotifyTxTimeout(const Com_IPduConfigType *layout)
{
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        const Com_TxTimeoutNotificationType *notification =
            Com_TxSignalConfigs[index].TimeoutNotification;

        if (notification != NULL_PTR) {
            Com_TxTimeoutCallbacks[notification->CallbackIndex](
                notification->Handle);
        }
    }
}
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */

#if (COM_TX_TIMEOUT_DEM) == STD_ON
/**
 * @brief Report each bound signal or group leader outside TxIPdu.
 * @param[in] layout Non-null immutable I-PDU layout borrowed for this call.
 * @param[in] status PREFAILED on expiry or PREPASSED on monitored success.
 * @see SWS_Com_00304, SWS_Com_00909
 */
static void Com_ReportTxDeadline(const Com_IPduConfigType *layout,
                                 Dem_EventStatusType status)
{
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        Com_ReportTimeoutEvent(Com_TxSignalConfigs[index].TimeoutEvent, status);
    }
}
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */

/**
 * @brief Advance the cyclic phase independently of postponed requests.
 * @see SWS_Com_00776, SWS_Com_00478
 */
static void Com_AdvanceCycle(Com_TxBufferType *buffer)
{
#if (COM_IPDU_GROUP_COUNT) > 0u
    const uint32 periodTicks =
        Com_TxActive(buffer) ? buffer->Mode->PeriodTicks : 0u;
#else
    const uint32 periodTicks = buffer->Mode->PeriodTicks;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    if (periodTicks == 0u) {
        return;
    }
    if (buffer->CycleTicks != 0u) {
        --buffer->CycleTicks;
    }
    if (buffer->CycleTicks == 0u) {
        buffer->PendingRequests |= COM_TX_REQUEST_CYCLIC;
        /* Wait at zero until the first actual attempt. Later deadlines
         * stay on the original grid even when MDT delays submission. */
        if (buffer->CycleStarted) {
            buffer->CycleTicks = periodTicks;
        }
    }
}

/**
 * @brief Determine the MDT for one merged submission under TxIPdu.
 * @see SWS_Com_00471, SWS_Com_00789, SWS_Com_00388
 */
static uint32 Com_SubmissionDelay(const Com_TxIPduConfigType *ipdu,
                                  Com_TxRequestType requests)
{
#if (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF
    if ((requests & (COM_TX_EVENT_SOURCES | COM_TX_EXPLICIT_SOURCES)) == 0u) {
        return 0u;
    }
#else
    (void)requests;
#endif /* (COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) == STD_OFF */
    return ipdu->MinimumDelayTicks;
}

#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
/**
 * @brief Retain independent explicit and mode-specific retry sources.
 * @see SWS_Com_00773, SWS_Com_00494, SWS_Com_00789
 */
static Com_TxRequestType Com_RetrySource(Com_TxRequestType requests)
{
    /* An initial event keeps its MDT eligibility even when a repetition
     * becomes due during consecutive rejections. */
    Com_TxRequestType retry = COM_TX_REQUEST_NONE;
    if ((requests & COM_TX_EXPLICIT_SOURCES) != 0u) {
        retry = COM_TX_RETRY_EXPLICIT;
    }
    if ((requests & COM_TX_EVENT_SOURCES) != 0u) {
        retry |= COM_TX_RETRY_EVENT;
    } else if ((requests &
                (COM_TX_REQUEST_REPETITION | COM_TX_RETRY_REPETITION)) != 0u) {
        retry |= COM_TX_RETRY_REPETITION;
    } else if ((requests & COM_TX_CYCLIC_SOURCES) != 0u) {
        retry |= COM_TX_RETRY_CYCLIC;
    } else {
        /* An explicit request alone carries no repetition credit. */
    }
    return retry;
}
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */

#if (COM_TX_TP_COUNT) > 0
/**
 * @brief Look up the session bound at initialization.
 * @param[in] id Validated local transmit handle.
 * @return Com-owned session valid until deinitialization, or NULL_PTR
 *         for NORMAL. Access mutable state under TxIPdu.
 */
static Com_TpTxSessionType *Com_TpTxSession(PduIdType id)
{
    const uint16 slot = Com_TxIPdus[id].TpSlot;
    return (slot == 0u) ? NULL_PTR : &Com_TpTxSessions[slot - 1u];
}
#endif /* (COM_TX_TP_COUNT) > 0 */

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
/**
 * @brief Transfer a user trigger without consuming other outstanding writes.
 * @param[in] id Validated local Tx I-PDU handle.
 * @param[in] from Mask of trigger stages to consume.
 * @param[in] to Destination stage, or zero for a terminal confirmation.
 * @pre The caller holds TxIPdu.
 * @see SWS_Com_00479, SWS_Com_00305
 */
static void Com_MoveTxTriggers(PduIdType id, uint32 from, uint32 to)
{
    const Com_IPduConfigType *layout = &Com_TxIPdus[id].Layout;
    for (uint32 i = 0u; i < layout->SignalCount; ++i) {
        const uint32 index =
            Com_TxSignalIndex(Com_TxSignalRefs[layout->FirstRef + i]);
        const uint32 stages = Com_TxTriggers[index];
        if ((stages & from) != 0u) {
            Com_TxTriggers[index] = (uint8)((stages & ~from) | to);
        }
    }
}
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

/**
 * @brief Advance spacing without shifting an established cyclic phase.
 * @param[in,out] buffer Non-null Com buffer borrowed under TxIPdu.
 * @param[in] requests Sources due at this opportunity, even on skip or veto.
 * @see SWS_Com_00478, SWS_Com_00863
 */
static void Com_AdvanceTxGrid(Com_TxBufferType *buffer,
                              Com_TxRequestType requests)
{
    if (!buffer->CycleStarted && ((requests & COM_TX_REQUEST_CYCLIC) != 0u)) {
        buffer->CycleStarted = TRUE;
        buffer->CycleTicks = buffer->Mode->PeriodTicks;
    }

    /* Count even a veto for spacing, never for credit. An independent
     * cyclic or explicit submission leaves the repetition grid intact. */
    if ((buffer->Sequence.Remaining != 0u) &&
        ((requests & (COM_TX_REQUEST_EVENT | COM_TX_REQUEST_REPETITION)) !=
         0u)) {
        buffer->Sequence.RepetitionTicks = buffer->Mode->RepetitionPeriodTicks;
    }
}

/**
 * @brief Set acknowledgement eligibility and arm monitoring under TxIPdu.
 * @param[in] id Validated Com Tx handle.
 * @param[in] requests Sources left after the dispatch hook.
 * @see SWS_Com_00305, SWS_Com_00494, SWS_Com_00773, SWS_Com_00774
 */
static void Com_StartTxRequest(PduIdType id, Com_TxRequestType requests)
{
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    /* A retry alone inherits the rejected request's eligibility. It
     * cannot start a new deadline, even after switching to NONE. */
    if ((requests & ~COM_TX_RETRIES) == 0u) {
        return;
    }
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    Com_TxBufferType *buffer = &Com_TxBuffers[id];
    /* Replacing a repeated event removes its event bit but can leave
     * a merged cycle. Only a surviving explicit send or an event with
     * zero repetitions can still acknowledge the sampled image. */
    if (buffer->SubmittingRequests == COM_TX_REQUEST_NONE) {
        buffer->AttemptSingle =
            (requests & (COM_TX_EXPLICIT_SOURCES | COM_TX_REQUEST_EVENT)) != 0u;
    } else {
        buffer->AttemptSingle = (buffer->Sequence.Remaining == 0u) ||
                                ((requests & ~COM_TX_INDEPENDENT) == 0u);
    }
#elif (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    (void)requests;
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
    Com_ArmTxDeadline(id, FALSE);
}

/**
 * @brief Sample an eligible I-PDU before its dispatch hook and route.
 * @param[in,out] entry Non-null batch entry owned by the serial Tx tick.
 *                     A retained image outlives the entry until confirmation
 *                     or final stop. Other IF images expire on return.
 * @see SWS_Com_00832, SWS_Com_00887, SWS_Com_00773, SWS_Com_00719
 * @see SWS_Com_00698, SWS_Com_00828, SWS_Com_00062
 * @see SWS_Com_00305, SWS_Com_00494
 */
static void Com_SubmitTxIPdu(Com_TxDispatchType *entry)
{
    const PduIdType id = entry->Id;
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
    Com_TxBufferType *buffer = &Com_TxBuffers[id];

    /* A notification or an earlier hook can revoke this selection. */
    SchM_Enter_Com_TxIPdu();
    if (buffer->ScheduledRequests == COM_TX_REQUEST_NONE) {
        SchM_Exit_Com_TxIPdu();
        return;
    }
    /* Notifications and earlier hooks may have committed new data. Sample
     * length, bytes and ID together before releasing TxIPdu on any attempt.
     * Only the temporary ID selected for this request takes precedence. */
    uint8 *payload = Com_TxFrames[id];
#if (COM_TX_TP_COUNT) > 0
    Com_TpTxSessionType *session = Com_TpTxSession(id);
    if (session != NULL_PTR) {
        payload = session->Data;
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
    /* Sample before the hook. A retry or a new mode can carry a previously
     * unconfirmed trigger. Keep accepted one-shot frames independent. */
    const uint8 stage = (buffer->Sequence.Remaining != 0u)
                            ? COM_TX_TRIGGER_SEQUENCE
                            : COM_TX_TRIGGER_SAMPLED;
    Com_MoveTxTriggers(id,
                       COM_TX_TRIGGER_PENDING | COM_TX_TRIGGER_SAMPLED |
                           COM_TX_TRIGGER_SEQUENCE,
                       stage);
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
    entry->Length = buffer->Image.Length;
    Com_CopyArray(payload, buffer->Image.Data, entry->Length);
    uint8 *metaData = NULL_PTR;
#if COM_HAS_TX_METADATA
    if (ipdu->MetaData != NULL_PTR) {
        const uint16 slot = ipdu->MetaData->Slot;
#if ((COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON) && ((COM_TX_CALLOUT_COUNT) > 0)
        if (ipdu->TriggerTransmit && (ipdu->TriggerTransmitCalloutSlot != 0u)) {
            Com_PullId = Com_TxIds[slot];
        }
#endif /* Routed pulls with callouts */
        if (!Com_TxMetaData[slot].Frozen) {
            Com_TxMetaData[slot].Scheduled = Com_TxIds[slot];
        }
        metaData = Com_TxMetaData[slot].Scheduled.Bytes;
    }
#endif /* COM_HAS_TX_METADATA */
#if (COM_TX_CALLOUT_COUNT) > 0
    boolean accepted = TRUE;
    if (ipdu->CalloutSlot != 0u) {
        /* Only edits to the packed bytes survive. Never pass modified
         * pointers, length or address to the router. */
        PduInfoType outgoing = { payload, NULL_PTR, entry->Length };
#if COM_HAS_TX_METADATA
        Com_MetaDataValueType selected;
        if (metaData != NULL_PTR) {
            Com_CopyArray(selected.Bytes, metaData, Com_TxMetaBytes(id));
            outgoing.MetaDataPtr = selected.Bytes;
        }
#endif /* COM_HAS_TX_METADATA */
        SchM_Exit_Com_TxIPdu();
        accepted = Com_TxIpduCallouts[ipdu->CalloutSlot - 1u](id, &outgoing);
        SchM_Enter_Com_TxIPdu();
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
    /* Writes from the hook may revoke a mode or replace a sequence.
     * Later requests stay pending even if this opportunity is vetoed. */
    const Com_TxRequestType requests = buffer->ScheduledRequests;
    buffer->ScheduledRequests = COM_TX_REQUEST_NONE;
    Com_AdvanceTxGrid(buffer, requests);
#if (COM_TX_CALLOUT_COUNT) > 0
    if (!accepted || (requests == COM_TX_REQUEST_NONE)) {
        SchM_Exit_Com_TxIPdu();
        return;
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
    const uint32 delay = Com_SubmissionDelay(ipdu, requests);
    buffer->Submitting = TRUE;
    buffer->SubmittingRequests = requests;
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    buffer->InlinePrepassed = FALSE;
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    buffer->InlineAck = FALSE;
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_TX_CALLOUT_COUNT) > 0
    /* A surviving pure MIXED cycle may count toward a new event. A
     * replaced event or repetition cannot, even if a merged cycle or
     * retry survives. Its inline result still belongs to this call. */
    if (((buffer->PendingRequests & COM_TX_REQUEST_EVENT) != 0u) &&
        ((entry->Sources & ~COM_TX_INDEPENDENT) != 0u)) {
        buffer->SubmittingRequests = COM_TX_REQUEST_NONE;
    }
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF
    /* A rejected attempt also starts MDT. CanIf may confirm inline. */
    buffer->DelayTicks = delay;
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_OFF */

    Com_StartTxRequest(id, requests);
#if (COM_TX_TP_COUNT) > 0
    /* Reserve before routing. CanTp may copy and finish synchronously.
     * No post-call write may re-open an already completed session. */
    if (session != NULL_PTR) {
        session->Length = entry->Length;
        session->Cursor = 0u;
        session->Confirmed = 0u;
        session->Phase = COM_TP_TX_ACTIVE;
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_TX_RETAINED_COUNT) > 0u
    const uint32 held = ipdu->Retention.Slot;
    if (held != 0u) {
        /* A confirmation may arrive before PduR_ComTransmit returns. */
        Com_TxHolds[held - 1u] = COM_COPY_PENDING;
    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
    PduInfoType pdu = { payload, metaData, entry->Length };
#if (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    if (ipdu->TriggerTransmit) {
        Com_ActivePull = entry;
        pdu.SduDataPtr = NULL_PTR;
    }
#endif /* (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
    SchM_Exit_Com_TxIPdu();

    const Std_ReturnType result = PduR_ComTransmit(ipdu->PduRId, &pdu);

    SchM_Enter_Com_TxIPdu();
#if (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
    Com_ActivePull = NULL_PTR;
#endif /* (COM_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#if (COM_TX_RETAINED_COUNT) > 0u
#if (COM_IPDU_GROUP_COUNT) > 0u
    /* A stop after inline confirmation revokes the old return's writes,
     * not the acknowledgement already earned. */
    const boolean stoppedInline =
        (held != 0u) && (Com_TxHolds[held - 1u] == COM_COPY_STOPPED);
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    if (held != 0u) {
        Com_CopyPhaseType *phase = &Com_TxHolds[held - 1u];
#if (COM_IPDU_GROUP_COUNT) > 0u
        /* Only a stop revokes ownership without crediting an inline result.
         * A late confirmation may already have drained the old handle. */
        const boolean stoppedBeforeResult =
            buffer->Submitting && (*phase != COM_COPY_PENDING);
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
        if ((result != E_OK) || (*phase == COM_COPY_PROCESSING) ||
            (*phase == COM_COPY_STOPPED)) {
            *phase = COM_COPY_IDLE;
        }
#if (COM_IPDU_GROUP_COUNT) > 0u
        if (stoppedBeforeResult) {
            buffer->Submitting = FALSE;
            SchM_Exit_Com_TxIPdu();
            if (result == E_OK) {
                Com_ReportTxLoss();
            }
            return;
        }
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */
    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#if (COM_TX_TP_COUNT) > 0
    if ((result != E_OK) && (session != NULL_PTR)) {
        session->Phase = COM_TP_TX_IDLE;
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
    if (result == E_OK) {
        /* CanIf can confirm inline while an older hardware frame is pending.
         * Only a newly accepted asynchronous write owns the next callback. */
        if (buffer->Submitting) {
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
            Com_MoveTxTriggers(id, COM_TX_TRIGGER_SAMPLED,
                               COM_TX_TRIGGER_SUBMITTED);
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
            buffer->ReloadDelay = delay != 0u;
            buffer->Sequence.InFlight = buffer->SubmittingRequests;
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
            buffer->SingleInFlight = buffer->AttemptSingle;
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
        }
#if ((COM_TX_RETAINED_COUNT) > 0u) && ((COM_IPDU_GROUP_COUNT) > 0u)
        if (!stoppedInline)
#endif /* Retained Tx groups */
        {
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
            buffer->DelayTicks = delay;
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
            if (ipdu->ClearUpdateBit == COM_CLEAR_ON_TRANSMIT) {
                Com_ClearTxUpdateBits(id);
            }
        }
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
    } else {
        /* Keep writes made during dispatch. The next tick snapshots the
         * latest length and bytes together (SWS_Com_00773). */
        buffer->PendingRequests |= Com_RetrySource(requests);
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
    }
    buffer->Submitting = FALSE;
    /* Finish MDT and Transmit clearing before any synchronous callback
     * can rewrite the image or restart the group (SWS_Com_00787). */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    const boolean prepassed = (result == E_OK) && buffer->InlinePrepassed;
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    const boolean notify = (result == E_OK) && buffer->InlineAck;
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
    SchM_Exit_Com_TxIPdu();
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    if (prepassed) {
        Com_ReportTxDeadline(&ipdu->Layout, DEM_EVENT_STATUS_PREPASSED);
    }
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    if (notify) {
        Com_NotifyTxAck(&ipdu->Layout);
    }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
}

/**
 * @brief Expire monitoring before merging due requests for each I-PDU.
 * @see SWS_Com_00392, SWS_Com_00812, SWS_Com_00775, SWS_Com_00478
 */
void Com_MainFunctionTx_Host(void)
{
    if (Com_GetStatus() != COM_INIT) {
        return;
    }

    /* Select eligible requests and their explicit overrides now. Each
     * surviving request samples its own image after notifications. */
#if (COM_TX_TP_COUNT) > 0
    uint32 skipped = 0u;
#endif /* (COM_TX_TP_COUNT) > 0 */
    uint32 count = 0u;

    SchM_Enter_Com_TxIPdu();
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        Com_TxBufferType *buffer = &Com_TxBuffers[id];
        Com_TxDeadlineType *deadline = &Com_TxDeadlines[id];

        const boolean timeout = deadline->RemainingTicks == 1u;
#if COM_TX_HAS_TIMEOUT_NOTICES
        Com_TxExpired[id] = timeout;
#endif /* COM_TX_HAS_TIMEOUT_NOTICES */
        if (deadline->RemainingTicks != 0u) {
            --deadline->RemainingTicks;
        }
        if (timeout) {
#if (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON
            /* Expire old work before advancing this tick's cyclic slot
             * (SWS_Com_00775). */
            buffer->PendingRequests = COM_TX_REQUEST_NONE;
#endif /* (COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON */
            buffer->DelayTicks = 0u;
            if (buffer->Sequence.Remaining != 0u) {
                Com_EndTxSequence(buffer, COM_TX_INDEPENDENT);
            }
#if ((COM_TX_TP_COUNT) > 0) && ((COM_CANCELLATION_SUPPORT) == STD_ON)
            if (Com_TxIPdus[id].CancelOnTimeout) {
                /* MISRA C:2025 D4.7. Ignore the return per SWS_Com_00708.
                 * Only confirmation can free the image. Allow inline failure
                 * before deciding whether MDT-delayed work can run this tick
                 * (SWS_Com_00812), ahead of user timeout notifications. */
                SchM_Exit_Com_TxIPdu();
                (void)PduR_ComCancelTransmit(Com_TxIPdus[id].PduRId);
                SchM_Enter_Com_TxIPdu();
            }
#endif /* TP cancellation enabled */
        } else if (buffer->DelayTicks != 0u) {
            --buffer->DelayTicks;
        } else {
            /* With MDT idle, repetitions and cyclic slots still advance. */
        }
        if (buffer->Sequence.RepetitionTicks != 0u) {
            --buffer->Sequence.RepetitionTicks;
            if (buffer->Sequence.RepetitionTicks == 0u) {
                buffer->PendingRequests |= COM_TX_REQUEST_REPETITION;
            }
        }
        Com_AdvanceCycle(buffer);
        if ((buffer->DelayTicks == 0u) &&
            (buffer->PendingRequests != COM_TX_REQUEST_NONE)) {
#if (COM_TX_RETAINED_COUNT) > 0u
            const uint32 held = Com_TxIPdus[id].Retention.Slot;
            if ((held != 0u) && (Com_TxHolds[held - 1u] != COM_COPY_IDLE)) {
                /* Keep all sources queued until this handle is free. */
                continue;
            }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#if (COM_TX_TP_COUNT) > 0
            const Com_TpTxSessionType *session = Com_TpTxSession((PduIdType)id);
            /* A stopped transfer has no claim on work queued after restart. */
            if ((session != NULL_PTR) &&
                (session->Phase == COM_TP_TX_DRAINING)) {
                continue;
            }
            if ((session != NULL_PTR) && (session->Phase == COM_TP_TX_ACTIVE)) {
                /* Only explicit requests wait for release (SWS_Com_00863,
                 * SWS_Com_00867, SWS_Com_00868). Keep the repetition grid. */
                const Com_TxRequestType due = buffer->PendingRequests;
                if ((due & ~COM_TX_EXPLICIT_SOURCES) != 0u) {
                    ++skipped;
                    Com_AdvanceTxGrid(buffer, due);
                    buffer->PendingRequests &= COM_TX_EXPLICIT_SOURCES;
                }
                continue;
            }
#endif /* (COM_TX_TP_COUNT) > 0 */
            buffer->ScheduledRequests = buffer->PendingRequests;
            buffer->PendingRequests = COM_TX_REQUEST_NONE;
            Com_TxDispatchType *entry = &Com_TxBatch[count];
            entry->Id = (PduIdType)id;
#if (COM_TX_CALLOUT_COUNT) > 0
            entry->Sources = buffer->ScheduledRequests;
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
#if COM_HAS_TX_METADATA
            const Com_MetaDataConfigType *item = Com_TxIPdus[id].MetaData;
            if (item != NULL_PTR) {
                Com_TxMetaDataType *slot = &Com_TxMetaData[item->Slot];
                slot->Frozen = ((buffer->ScheduledRequests &
                                 COM_TX_EXPLICIT_SOURCES) != 0u) &&
                               slot->Temporary;
                if (slot->Frozen) {
                    slot->Scheduled = slot->Pending;
                }
            }
#endif /* COM_HAS_TX_METADATA */
            ++count;
        }
    }
    SchM_Exit_Com_TxIPdu();

#if (COM_TX_TP_COUNT) > 0
    for (uint32 i = 0u; i < skipped; ++i) {
        (void)Det_ReportRuntimeError(COM_MODULE_ID, 0u, COM_SID_MAIN_TX,
                                     COM_E_SKIPPED_TRANSMISSION);
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if COM_TX_HAS_TIMEOUT_NOTICES
    /* All user callbacks for an I-PDU precede its Dem events (SWS_Com_00304). */
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        if (Com_TxExpired[id]) {
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
            Com_NotifyTxTimeout(&Com_TxIPdus[id].Layout);
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
            Com_ReportTxDeadline(&Com_TxIPdus[id].Layout,
                                 DEM_EVENT_STATUS_PREFAILED);
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
        }
    }
#endif /* COM_TX_HAS_TIMEOUT_NOTICES */
#if ((COM_RETRY_FAILED_TRANSMIT_REQUESTS) == STD_ON) && \
    ((COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u)
    /* Only timeout callbacks may merge a new event into a due retry.
     * Close this window for all handles before the first dispatch hook. */
    SchM_Enter_Com_TxIPdu();
    for (uint32 i = 0u; i < count; ++i) {
        Com_TxBufferType *buffer = &Com_TxBuffers[Com_TxBatch[i].Id];
        if ((buffer->ScheduledRequests & COM_TX_RETRIES) != 0u) {
            if ((buffer->PendingRequests & COM_TX_REQUEST_EVENT) != 0u) {
                buffer->ScheduledRequests |= COM_TX_REQUEST_EVENT;
            }
#if (COM_TX_CALLOUT_COUNT) > 0
            Com_TxBatch[i].Sources = buffer->ScheduledRequests;
#endif /* (COM_TX_CALLOUT_COUNT) > 0 */
            buffer->PendingRequests &= COM_TX_REQUEST_EXPLICIT;
        }
    }
    SchM_Exit_Com_TxIPdu();
#endif /* Retry with Tx timeout callbacks */
    for (uint32 i = 0u; i < count; ++i) {
        Com_SubmitTxIPdu(&Com_TxBatch[i]);
    }
}

/**
 * @brief Consume one confirmation for the submitted I-PDU under TxIPdu.
 * @param[in,out] buffer Non-null Com state borrowed under TxIPdu.
 * @param[in] ipdu Matching non-null configuration borrowed for this call.
 * @param[in] success Whether the result can credit this sequence.
 * @retval TRUE This result counts toward the active N-Times event.
 * @retval FALSE The event earned no credit.
 * @see SWS_Com_00305, SWS_Com_00494, SWS_Com_00308, SWS_Com_00469
 */
static boolean Com_ConfirmTxAttempt(Com_TxBufferType *buffer,
                                    const Com_TxIPduConfigType *ipdu,
                                    boolean success)
{
    Com_TxSequenceType *sequence = &buffer->Sequence;
    const boolean inlineResult = buffer->Submitting;
    const Com_TxRequestType sources =
        inlineResult ? buffer->SubmittingRequests : sequence->InFlight;
    if (inlineResult) {
        /* Inline delivery leaves a previous hardware write outstanding. */
        buffer->Submitting = FALSE;
    } else {
        if (success && buffer->ReloadDelay && (buffer->DelayTicks != 0u)) {
            buffer->DelayTicks = ipdu->MinimumDelayTicks;
        }
        buffer->ReloadDelay = FALSE;
        sequence->InFlight = COM_TX_REQUEST_NONE;
    }
    /* A standalone explicit send cannot satisfy a pending repetition. */
    if (success && ((sources & ~COM_TX_EXPLICIT_SOURCES) != 0u) &&
        (sequence->Remaining != 0u)) {
        --sequence->Remaining;
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief Commit a NORMAL or TP result before notifying the application.
 * @param[in] txPduId Validated local transmit handle.
 * @param[in] result Only E_OK can clear update bits and stop monitoring.
 */
static void Com_FinishTx(PduIdType txPduId, Std_ReturnType result)
{
    Com_TxBufferType *buffer = &Com_TxBuffers[txPduId];
    const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[txPduId];
    SchM_Enter_Com_TxIPdu();
#if (COM_TX_RETAINED_COUNT) > 0u
    const uint32 slot = ipdu->Retention.Slot;
    if (slot != 0u) {
        /* Either result releases the payload. A stopped I-PDU has already
         * lost its credit and its payload (SWS_Com_00952, SWS_Com_00953). */
        Com_CopyPhaseType *phase = &Com_TxHolds[slot - 1u];
        if (*phase != COM_COPY_PENDING) {
            if (*phase == COM_COPY_DRAINING) {
                /* Block independent pulls until the old call returns. */
                *phase = buffer->Submitting ? COM_COPY_STOPPED : COM_COPY_IDLE;
            }
            SchM_Exit_Com_TxIPdu();
            return;
        }
        *phase = buffer->Submitting ? COM_COPY_PROCESSING : COM_COPY_IDLE;
    }
#endif /* (COM_TX_RETAINED_COUNT) > 0u */
#if (COM_TX_TP_COUNT) > 0
    Com_TpTxSessionType *session = Com_TpTxSession(txPduId);
    if (session != NULL_PTR) {
        const boolean active = session->Phase == COM_TP_TX_ACTIVE;
        session->Phase = COM_TP_TX_IDLE;
        if (!active) {
            /* A draining or duplicate result releases the slot only. */
            SchM_Exit_Com_TxIPdu();
            return;
        }
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
#if (COM_IPDU_GROUP_COUNT) > 0u
    const boolean success = (result == E_OK) && Com_TxActive(buffer);
#else
    const boolean success = result == E_OK;
#endif /* (COM_IPDU_GROUP_COUNT) > 0u */

#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
    /* An inline result belongs to the sampled image. An earlier accepted
     * hardware write can still return its own asynchronous confirmation. */
    uint8 source =
        buffer->Submitting ? COM_TX_TRIGGER_SAMPLED : COM_TX_TRIGGER_SUBMITTED;
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */
#if ((COM_TX_ACK_CALLBACK_COUNT) > 0u) || ((COM_TX_TIMEOUT_DEM) == STD_ON)
    const boolean inlineResult = buffer->Submitting;
#endif /* Tx acknowledgement or Dem reporting */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    const boolean single =
        inlineResult ? buffer->AttemptSingle : buffer->SingleInFlight;
    if (!inlineResult) {
        buffer->SingleInFlight = FALSE;
    }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    /* Snapshot before stopping or reloading the timer. Intermediate N-Times
     * successes count even when no user ACK is due (SWS_Com_00909). */
    const boolean prepassed =
        success && (Com_TxDeadlines[txPduId].RemainingTicks != 0u);
    if (inlineResult) {
        /* Dem monitor callbacks can run synchronously (SWS_Dem_01282). */
        buffer->InlinePrepassed = prepassed;
    }
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
    const boolean credited = Com_ConfirmTxAttempt(buffer, ipdu, success);
    const boolean final = credited && (buffer->Sequence.Remaining == 0u);
    if (final) {
        Com_EndTxSequence(buffer, COM_TX_INDEPENDENT);
    }
#if (COM_TX_ERROR_NOTIFICATION) == STD_ON
    /* A pure MIXED cycle can supply the final success (SWS_Com_00494).
     * Failure frees the lower slot but leaves the user trigger outstanding. */
    if (final) {
        source |= COM_TX_TRIGGER_SEQUENCE;
    }
    const uint8 next = success ? 0u : COM_TX_TRIGGER_SAMPLED;
    Com_MoveTxTriggers(txPduId, source, next);
#endif /* (COM_TX_ERROR_NOTIFICATION) == STD_ON */

    /* For N-Times only the final success ends monitoring. Ordinary sends
     * still accept a late success for the I-PDU (SWS_Com_00880). */
    if (success && (buffer->Sequence.Remaining == 0u)) {
        /* NONE-only I-PDUs expect external pulls (SWS_Com_00697). */
        Com_TxDeadlines[txPduId].RemainingTicks =
            Com_NoneOnly(ipdu) ? buffer->TimeoutTicks : 0u;
        if (ipdu->ClearUpdateBit == COM_CLEAR_ON_CONFIRMATION) {
            /* Confirmation clears all bits, even for signals rewritten
             * since submission. Keep data and queued triggers (SWS_Com_00577). */
            Com_ClearTxUpdateBits(txPduId);
        }
    }
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    /* A pending MIXED cycle may have become part of an event. Count it
     * once, even if it also supplied the last success (SWS_Com_00494). */
    const boolean notify = final || (success && single && !credited);
    if (inlineResult) {
        buffer->InlineAck = notify;
    }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
    SchM_Exit_Com_TxIPdu();
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    if (prepassed && !inlineResult) {
        Com_ReportTxDeadline(&ipdu->Layout, DEM_EVENT_STATUS_PREPASSED);
    }
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
    if (notify && !inlineResult) {
        Com_NotifyTxAck(&ipdu->Layout);
    }
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(COM_SID_TX_CONFIRMATION, COM_E_UNINIT);
    }
    /* Reject invalid results before they can consume a pending confirmation. */
    if ((TxPduId >= (COM_TX_IPDU_COUNT)) ||
        ((result != E_OK) && (result != E_NOT_OK))) {
        COM_STOP_OR_RETURN_VOID(COM_SID_TX_CONFIRMATION, COM_E_PARAM);
    }
#if (COM_TX_TP_COUNT) > 0
    if (Com_TxIPdus[TxPduId].Layout.Type == COM_TP) {
        COM_STOP_OR_RETURN_VOID(COM_SID_TX_CONFIRMATION, COM_E_PARAM);
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
    Com_FinishTx(TxPduId, result);
}

#if (COM_TX_TP_COUNT) > 0
/**
 * @brief Validate caller storage before taking TxIPdu.
 * @param[in] id Unchecked Com handle.
 * @param[in] info Borrowed descriptor or NULL_PTR. Payload is not accessed.
 * @param[in] retry Borrowed retry state or NULL_PTR for immediate release.
 * @param[in] availableDataPtr Borrowed output address, checked only for null.
 * @retval E_OK The handle, required pointers and retry state are valid.
 * @retval E_NOT_OK Invalid arguments or state with DET disabled.
 * @warning DET stops on invalid calls.
 */
static Std_ReturnType Com_CheckTxCopy(PduIdType id, const PduInfoType *info,
                                      const RetryInfoType *retry,
                                      const PduLengthType *availableDataPtr)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN(COM_SID_COPY_TX_DATA, COM_E_UNINIT, E_NOT_OK);
    }
    if ((id >= (COM_TX_IPDU_COUNT)) ||
        (Com_TxIPdus[id].Layout.Type != COM_TP)) {
        COM_STOP_OR_RETURN(COM_SID_COPY_TX_DATA, COM_E_PARAM, E_NOT_OK);
    }
    if ((info == NULL_PTR) || (availableDataPtr == NULL_PTR) ||
        ((info->SduLength != 0u) && (info->SduDataPtr == NULL_PTR))) {
        COM_STOP_OR_RETURN(COM_SID_COPY_TX_DATA, COM_E_PARAM_POINTER, E_NOT_OK);
    }
    /* A malformed state is a parameter error. A valid rewind still needs
     * the live session bounds under TxIPdu (SWS_Com_00693, SWS_Com_91014). */
    if ((retry != NULL_PTR) && (retry->TpDataState != TP_DATACONF) &&
        (retry->TpDataState != TP_DATARETRY) &&
        (retry->TpDataState != TP_CONFPENDING)) {
        COM_STOP_OR_RETURN(COM_SID_COPY_TX_DATA, COM_E_PARAM, E_NOT_OK);
    }
    return E_OK;
}

/**
 * @brief Copy a validated request atomically under TxIPdu.
 * @param[in,out] session Non-null Com session borrowed under the lock.
 * @param[in] info Validated caller descriptor, borrowed as in Com_CopyTxData.
 * @param[in] retry Optional caller-owned acknowledgement for this call.
 * @param[out] availableDataPtr Validated caller storage for remaining bytes.
 * @retval BUFREQ_OK Complete copy or query.
 * @retval BUFREQ_E_BUSY Requested bytes exceed those available.
 * @retval BUFREQ_E_NOT_OK Inactive session or invalid retry.
 */
static BufReq_ReturnType Com_CopyTxSegment(Com_TpTxSessionType *session,
                                           const PduInfoType *info,
                                           const RetryInfoType *retry,
                                           PduLengthType *availableDataPtr)
{
    if (session->Phase != COM_TP_TX_ACTIVE) {
        return BUFREQ_E_NOT_OK;
    }

    /* Confirmed <= Cursor <= Length. Check rewind and the complete request
     * before committing either state change, including zero-byte queries. */
    PduLengthType cursor = session->Cursor;
    PduLengthType confirmed = session->Confirmed;
    if (retry != NULL_PTR) {
        if (retry->TpDataState == TP_DATACONF) {
            confirmed = cursor;
        } else if (retry->TpDataState == TP_DATARETRY) {
            if (retry->TxTpDataCnt > (cursor - confirmed)) {
                return BUFREQ_E_NOT_OK;
            }
            cursor -= retry->TxTpDataCnt;
        } else {
            /* TP_CONFPENDING preserves the unconfirmed window. */
        }
    }
    const PduLengthType size = info->SduLength;
    if (size > (session->Length - cursor)) {
        return BUFREQ_E_BUSY;
    }
    if (size != 0u) {
        (void)memcpy(info->SduDataPtr, &session->Data[cursor], size);
        cursor += size;
    }
    session->Cursor = cursor;
    session->Confirmed = (retry == NULL_PTR) ? cursor : confirmed;
    *availableDataPtr = session->Length - cursor;
    return BUFREQ_OK;
}

BufReq_ReturnType Com_CopyTxData(PduIdType id, const PduInfoType *info,
                                 const RetryInfoType *retry,
                                 PduLengthType *availableDataPtr)
{
    if (Com_CheckTxCopy(id, info, retry, availableDataPtr) != E_OK) {
        return BUFREQ_E_NOT_OK;
    }
    Com_TpTxSessionType *session = Com_TpTxSession(id);
    SchM_Enter_Com_TxIPdu();
    const BufReq_ReturnType result =
        Com_CopyTxSegment(session, info, retry, availableDataPtr);
    SchM_Exit_Com_TxIPdu();
    return result;
}

void Com_TpTxConfirmation(PduIdType id, Std_ReturnType result)
{
    if (Com_GetStatus() != COM_INIT) {
        COM_STOP_OR_RETURN_VOID(COM_SID_TP_TX_CONFIRMATION, COM_E_UNINIT);
    }
    if ((id >= (COM_TX_IPDU_COUNT)) ||
        (Com_TxIPdus[id].Layout.Type != COM_TP) ||
        ((result != E_OK) && (result != E_NOT_OK))) {
        COM_STOP_OR_RETURN_VOID(COM_SID_TP_TX_CONFIRMATION, COM_E_PARAM);
    }
    Com_FinishTx(id, result);
}
#endif /* (COM_TX_TP_COUNT) > 0 */

#define COM_STOP_SEC_CODE
#include "Com_MemMap.h" /* IWYU pragma: keep */
#endif                  /* (COM_TX_IPDU_COUNT) > 0u */
