/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file foundation_types.c
 * @brief Check host scalar mappings, symbols and field order at compile time.
 */

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Platform_Types.h"
#include "Std_Types.h"

#include "support/check_type.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

_Static_assert(CHAR_BIT == 8, "Eight-bit bytes required");
_Static_assert(CPU_TYPE == CPU_TYPE_64 && CPU_BIT_ORDER == LSB_FIRST &&
                   CPU_BYTE_ORDER == LOW_BYTE_FIRST,
               "x86-64 host mapping");

CHECK_TYPE((uint8)0, uint8_t);
/* Com accesses floating-point object representations through uint8. */
CHECK_TYPE((uint8)0, unsigned char);
CHECK_TYPE((uint16)0, uint16_t);
CHECK_TYPE((uint32)0, uint32_t);
CHECK_TYPE((uint64)0, uint64_t);
CHECK_TYPE((sint8)0, int8_t);
CHECK_TYPE((sint16)0, int16_t);
CHECK_TYPE((sint32)0, int32_t);
CHECK_TYPE((sint64)0, int64_t);
CHECK_TYPE((uint8_least)0, uint_least8_t);
CHECK_TYPE((uint16_least)0, uint_least16_t);
CHECK_TYPE((uint32_least)0, uint_least32_t);
CHECK_TYPE((sint8_least)0, int_least8_t);
CHECK_TYPE((sint16_least)0, int_least16_t);
CHECK_TYPE((sint32_least)0, int_least32_t);
CHECK_TYPE((VoidPtr)0, void *);
CHECK_TYPE((ConstVoidPtr)0, const void *);
CHECK_TYPE((StatusType)0, unsigned char);
CHECK_TYPE((boolean)0, _Bool);
_Static_assert(sizeof(float32) == 4 && sizeof(float64) == 8,
               "Floating-point widths");

#if !TRUE || FALSE || STD_ON != 1 || STD_OFF != 0
#error "Boolean and configuration symbols must work in preprocessor conditions"
#endif /* !TRUE || FALSE || STD_ON != 1 || STD_OFF != 0 */
CHECK_TYPE((Std_ReturnType)0, uint8);
_Static_assert(E_OK == 0 && E_NOT_OK == 1, "Service results");
_Static_assert(STD_HIGH == 1 && STD_LOW == 0 && STD_ACTIVE == 1 &&
                   STD_IDLE == 0,
               "Physical and logical states");

CHECK_TYPE((PduIdType)0, uint16);
CHECK_TYPE((PduLengthType)0, uint32);
_Static_assert(BUFREQ_OK == 0 && BUFREQ_E_NOT_OK == 1 && BUFREQ_E_BUSY == 2 &&
                   BUFREQ_E_OVFL == 3,
               "Transport buffer results");
_Static_assert(TP_STMIN == 0 && TP_BS == 1 && TP_BC == 2,
               "Transport parameter selectors");
_Static_assert(TP_DATACONF == 0 && TP_DATARETRY == 1 && TP_CONFPENDING == 2,
               "Transport data states");
CHECK_TYPE(((RetryInfoType){ 0 }).TpDataState, TpDataStateType);
CHECK_TYPE(((RetryInfoType){ 0 }).TxTpDataCnt, PduLengthType);
_Static_assert(offsetof(RetryInfoType, TpDataState) <
                   offsetof(RetryInfoType, TxTpDataCnt),
               "Transport retry field order");
_Static_assert(offsetof(PduInfoType, SduDataPtr) <
                       offsetof(PduInfoType, MetaDataPtr) &&
                   offsetof(PduInfoType, MetaDataPtr) <
                       offsetof(PduInfoType, SduLength),
               "PDU field order");
CHECK_TYPE((Can_IdType)0, uint32);
CHECK_TYPE((Can_HwHandleType)0, uint8);
_Static_assert(offsetof(Can_HwType, CanId) < offsetof(Can_HwType, Hoh) &&
                   offsetof(Can_HwType, Hoh) <
                       offsetof(Can_HwType, ControllerId),
               "CAN hardware object field order");
_Static_assert(CAN_BUSY == 0x02u, "CAN driver busy result");
_Static_assert(offsetof(Can_PduType, swPduHandle) <
                       offsetof(Can_PduType, length) &&
                   offsetof(Can_PduType, length) < offsetof(Can_PduType, id) &&
                   offsetof(Can_PduType, id) < offsetof(Can_PduType, sdu),
               "CAN transmit descriptor field order");
