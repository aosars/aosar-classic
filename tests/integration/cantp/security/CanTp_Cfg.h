/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanTp_Cfg.h
 * @brief Select independent pre-compile bindings for the frame peer.
 */
#ifndef CANTP_CFG_H
#define CANTP_CFG_H

/* One channel per bus, identical to the uninstrumented host. */
#define CANTP_CHANNEL_CAPACITY 2u

#if defined(TEST_SEV_MISMATCH)
/* The preprocessor sees zero while the compiler sees one. */
enum
{
    TEST_SEV_ENABLED = 1
};
#define CANTP_ENABLE_SECURITY_EVENT_REPORTING TEST_SEV_ENABLED
#elif defined(TEST_SEV_INVALID)
#define CANTP_ENABLE_SECURITY_EVENT_REPORTING 2u
#elif defined(TEST_SEV_OFF)
#define CANTP_ENABLE_SECURITY_EVENT_REPORTING STD_OFF
#else
#define CANTP_ENABLE_SECURITY_EVENT_REPORTING STD_ON
#endif /* Test reporting switch */

/* Each row binds one CanTp decision to a symbol imported by CanTp.c.
 * The empty profile omits the optional container entirely. In negative
 * builds both CANTP_TX_FLOW and 3u would alias WRONG_SN by value.
 * Catalog number 80 is not the recorder's local sequence event ID. */
#if defined(TEST_SEV_ALL)
#define CANTP_SECURITY_EVENT_REFS(bind) \
    bind(WFT_OVRN, Wait); \
    bind(TIMEOUT_A, Ar); \
    bind(TIMEOUT_CR, Cr); \
    bind(WRONG_SN, Sequence); \
    bind(NO_BUFFER, Overflow); \
    bind(INVALID_FS, Status); \
    bind(TIMEOUT_BS, Bs); \
    bind(UNEXP_PDU, Unexpected); \
    bind(PADDING, Padding); \
    bind(INVALID_TATYPE, Functional);
#elif defined(TEST_SEV_DUPLICATE)
#define CANTP_SECURITY_EVENT_REFS(bind) \
    bind(WRONG_SN, Sequence); \
    bind(WRONG_SN, Sequence);
#elif defined(TEST_SEV_UNKNOWN) || defined(TEST_SEV_OFF)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(WRONG_SN, Missing);
#elif defined(TEST_SEV_KEY)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(CANTP_TX_FLOW, Sequence);
#elif defined(TEST_SEV_NUMBER)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(3u, Sequence);
#elif defined(TEST_SEV_CATALOG)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(WRONG_SN, 80u);
#elif defined(TEST_SEV_DET)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(WRONG_SN, CANTP_E_COM);
#elif defined(TEST_SEV_SHIFT)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(WRONG_SN + 1u, Sequence);
#elif defined(TEST_SEV_OFFSET)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(WRONG_SN, Sequence + 1u);
#elif defined(TEST_SEV_SN)
#define CANTP_SECURITY_EVENT_REFS(bind) bind(WRONG_SN, Sequence);
#endif /* Test event references */

#endif /* CANTP_CFG_H */
