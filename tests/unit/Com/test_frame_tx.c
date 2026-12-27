/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file test_frame_tx.c
 * @brief Check frame-only Tx layouts when Rx enables TP address items.
 */

#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_TxConfig.h"
#include "Std_Types.h"
#include "unity.h"

#include <stdint.h>

void setUp(void)
{
}

void tearDown(void)
{
}

/* Give the layout check enough room even for a TP row. Otherwise a zero
 * budget would hide whether the metadata check rejected the binding. */
static boolean valid_layout(const Com_TxIPduConfigType *tx)
{
    uint8 occupied[COM_MAX_IPDU_LENGTH];
    Com_LayoutCheckType check = { .Occupied = occupied,
                                  .MaskBytes = sizeof(occupied),
                                  .TpCapacity = sizeof(occupied) };
    uint32 timeoutTicks = 0u;
    boolean assigned[COM_TX_SIGNAL_COUNT] = { [0] = FALSE };

    return Com_ValidateTxLayout(tx, assigned, &check, &timeoutTicks);
}

/* ECUC_Com_00017. Check the full table value before byte conversion. */
static void test_unused_areas_default(void)
{
    Com_TxIPduConfigType tx = Com_TxIPdus[ComConf_ComIPdu_Limit];

    tx.UnusedAreasDefault = 0u;
    TEST_ASSERT_TRUE(valid_layout(&tx));
    tx.UnusedAreasDefault = 256u;
    TEST_ASSERT_FALSE(valid_layout(&tx));
    tx.Layout.Type = COM_TP;
    TEST_ASSERT_FALSE(valid_layout(&tx));
    tx.UnusedAreasDefault = UINT32_MAX;
    TEST_ASSERT_FALSE(valid_layout(&tx));
    tx.UnusedAreasDefault = 255u;
    TEST_ASSERT_TRUE(valid_layout(&tx));
}

/* ADR-17. Only Rx uses TP. Equal byte counts do not make an address pair
 * interchangeable with the CAN ID on a NORMAL Tx route. */
static void test_frame_metadata(void)
{
    const Com_MetaDataValueType initial = { { 0x23u, 1u, 0u, 0u, 0u } };
    Com_MetaDataConfigType item = { .DefaultValue = &initial,
                                    .Items = { COM_CAN_ID_32, COM_NO_ITEM,
                                               COM_NO_ITEM } };
    Com_TxIPduConfigType tx = Com_TxIPdus[ComConf_ComIPdu_Limit];

    /* A valid reference index alone cannot supply a signal. */
    tx.Layout.SignalCount = 0u;
    TEST_ASSERT_FALSE(valid_layout(&tx));
    tx = Com_TxIPdus[ComConf_ComIPdu_Limit];
    tx.MetaData = &item;
    TEST_ASSERT_TRUE(valid_layout(&tx));
    item.Items[0] = COM_SOURCE_ADDRESS_16;
    item.Items[1] = COM_TARGET_ADDRESS_16;
    TEST_ASSERT_FALSE(valid_layout(&tx));

    /* Without Tx address storage only the unbound TP layout is valid. */
    tx.Layout.Type = COM_TP;
    TEST_ASSERT_FALSE(valid_layout(&tx));
    tx.MetaData = NULL_PTR;
    TEST_ASSERT_TRUE(valid_layout(&tx));
    tx.Layout.SignalCount = 0u;
    TEST_ASSERT_FALSE(valid_layout(&tx));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_unused_areas_default);
    RUN_TEST(test_frame_metadata);
    return UNITY_END();
}
