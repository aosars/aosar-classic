/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_comm.h
 * @brief Manage the serial host controller and receive ingress.
 *
 * One test task owns the fixture. Lifecycle operations run between
 * synchronous injections. A nested operation cannot change the fixture.
 */

#ifndef AOSAR_TEST_HOST_COMM_H
#define AOSAR_TEST_HOST_COMM_H

#include "host_can.h"

#include "Com.h"
#include "Det.h"
#include "Std_Types.h"

/** @brief Integration state, independent of controller and PDU modes. */
typedef enum
{
    HOST_RX_UNINIT,  /**< No device. Reads and injection are disabled. */
    HOST_RX_READY,   /**< Initial values can be read before startup. */
    HOST_RX_RUNNING, /**< Frames can reach CanIf. */
    HOST_RX_STOPPED  /**< Reads retain the last values. Ingress is closed. */
} host_rx_state;

/** @brief Reason for closed ingress while stopped. */
typedef enum
{
    HOST_RX_NO_STOP,   /**< No outstanding stop. */
    HOST_RX_REQUESTED, /**< Explicit stop with the controller still running. */
    HOST_RX_BUS_OFF    /**< Bus-off, including recovery before resume. */
} host_rx_stop_reason;

/** @brief Result of one preparation attempt. */
typedef enum
{
    HOST_COMM_PREPARED,
    HOST_COMM_BAD_STATE,
    HOST_COMM_BAD_CONFIG,
    HOST_COMM_DRIVER_BUSY
} host_comm_result;

/**
 * @brief Claim the controller and initialize modules with ingress closed.
 *
 * @param[in,out] device Free device to claim until teardown. A failed
 *                       attempt leaves the caller's device unchanged.
 * @param[in] det Hook configuration or NULL_PTR for empty lists. Keep hook
 *                arrays alive and immutable while the fixture is attached.
 * @retval HOST_COMM_PREPARED Com initialized with configured groups stopped.
 * @retval HOST_COMM_BAD_STATE The fixture is busy or already attached.
 * @retval HOST_COMM_BAD_CONFIG Invalid device resources or callback table.
 * @retval HOST_COMM_DRIVER_BUSY Another owner has claimed the device.
 * @note The test owns Det and SchM evidence across retries and rebuilds.
 */
host_comm_result host_comm_prepare(host_can_device *device,
                                   const Det_ConfigType *det);

/** @brief Inspect the fixture. @return Current integration state. */
host_rx_state host_rx_status(void);

/** @brief Inspect the stop cause. @return HOST_RX_NO_STOP unless stopped. */
host_rx_stop_reason host_rx_reason(void);

/**
 * @brief Start the ready controller and enable receive-only operation.
 * @retval TRUE Reception is running.
 * @retval FALSE Busy, not ready, or controller start or PDU mode rejected.
 *               PDU mode rejection triggers a stop request.
 */
boolean host_comm_start(void);

/**
 * @brief Close ingress without stopping the controller or resetting signals.
 * @retval TRUE Reception stopped by request.
 * @retval FALSE The fixture was busy or reception was not running.
 */
boolean host_rx_stop(void);

/**
 * @brief Run a scheduler tick with lifecycle changes and injection blocked.
 * @param[in] task Non-reentrant main function supplied by the test.
 * @retval TRUE The task returned and the controller is available again.
 * @retval FALSE Missing task, detached controller or nested call.
 */
boolean host_comm_tick(void (*task)(void));

/**
 * @brief Close ingress and inject a bus-off event through the CAN driver.
 * @retval TRUE Both controller recovery and explicit resume are required.
 * @retval FALSE The fixture was busy or the controller was not started.
 */
boolean host_comm_bus_off(void);

/**
 * @brief Confirm controller recovery while keeping reception stopped.
 * @retval TRUE The controller started. Call host_rx_resume() separately.
 * @retval FALSE Busy, no recovery pending or PDU mode selection failed.
 */
boolean host_comm_recover_controller(void);

/**
 * @brief Resume reception without resetting stored signals.
 *
 * Reception can resume from HOST_RX_STOPPED with a started controller.
 * After bus-off, call host_comm_recover_controller() first.
 * Controller recovery alone leaves reception stopped.
 *
 * @retval TRUE Reception resumed in HOST_RX_RUNNING.
 * @retval FALSE The fixture was busy, reception was not stopped, the
 *               controller was not started.
 *               The fixture state is unchanged.
 * @note Call between injections from the serial host task.
 */
boolean host_rx_resume(void);

/**
 * @brief Close ingress, disable reads and release the device and Det hooks.
 * @retval TRUE The fixture is uninitialized. Immutable routes stay loaded.
 * @retval FALSE Busy or uninitialized, or the controller rejected the stop.
 *               A rejected stop leaves ingress closed and the device attached.
 */
boolean host_comm_teardown(void);

/**
 * @brief Offer one Classical CAN or CAN FD frame to CanIf synchronously.
 *
 * @param[in] frame Caller-owned frame and payload borrowed for this call.
 *                  A null frame or payload is rejected.
 * @retval TRUE CanIf received the indication. It may still reject the frame.
 * @retval FALSE Ingress is closed, the fixture is busy or the driver
 *               rejected the input. CanIf received no indication.
 * @note Call from the serial host task. Nested injection is rejected.
 * @warning With CanIf development detection enabled, an invalid HRH
 *          reaching CanIf triggers a non-returning Det report.
 */
boolean host_rx_inject(const host_can_frame *frame);

/**
 * @brief Read a scalar while ready, running or stopped.
 * @param[in] signal Receive scalar outside serialized groups.
 * @param[out] value Non-null output for integer or IEEE 754 bits.
 * @retval E_OK Com copied the current value.
 * @retval COM_SERVICE_NOT_AVAILABLE Stopped I-PDUs supply their last value.
 *         Invalid or unavailable fixture reads leave the output unchanged.
 */
uint8 host_rx_read(Com_SignalIdType signal, uint64 *value);

#endif /* AOSAR_TEST_HOST_COMM_H */
