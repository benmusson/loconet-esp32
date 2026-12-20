#ifndef LOCONET_THROTTLE_H
#define LOCONET_THROTTLE_H

#include <stdbool.h>
#include <stdint.h>

#include "loconet.h"

/*
 * A LocoNet throttle: acquires a loco slot from the command station and drives it.
 *
 * Acquire (LocoNet PE):
 *   1. OPC_LOCO_ADR(address)        -> command station answers with OPC_SL_RD_DATA for the
 *                                      slot holding that address (or LONG_ACK: no free slot)
 *   2. OPC_MOVE_SLOTS(slot, slot)    -> "NULL move" marks the slot in use; answered with
 *                                      OPC_SL_RD_DATA showing it in use
 *   3. OPC_WR_SL_DATA with our throttle ID, so other devices can see who owns it
 * A slot already in use by another throttle is only taken when `steal` is set; a slot that
 * already carries our throttle ID (e.g. after a reboot) is re-adopted directly.
 *
 * Platform independent: the caller supplies time, feeds every received message to
 * loconet_throttle_handle_message() and calls loconet_throttle_tick() periodically
 * (from a task that may block, since these functions send). Not thread safe: serialise
 * calls for one throttle.
 */

#define LOCONET_THROTTLE_TIMEOUT_MS   2000    // per acquire step
#define LOCONET_THROTTLE_REFRESH_MS   60000   // keep-alive so the command station doesn't purge the slot
#define LOCONET_THROTTLE_MAX_FUNCTION 28

typedef enum LocoNetThrottleState {
    LOCONET_THROTTLE_IDLE = 0,      // not attached to a loco
    LOCONET_THROTTLE_REQUESTING,    // OPC_LOCO_ADR sent, waiting for slot data
    LOCONET_THROTTLE_CLAIMING,      // NULL move sent, waiting for the slot to show in use
    LOCONET_THROTTLE_IN_USE,        // we control the loco
    LOCONET_THROTTLE_FAILED,        // acquire failed; see error
    LOCONET_THROTTLE_LOST,          // was in use, but the slot was taken, freed or purged
} LocoNetThrottleState ;

typedef enum LocoNetThrottleError {
    LOCONET_THROTTLE_ERROR_NONE = 0,
    LOCONET_THROTTLE_ERROR_NO_FREE_SLOT,    // command station has no slot for the address
    LOCONET_THROTTLE_ERROR_IN_USE,          // another throttle has it (acquire with steal to take it)
    LOCONET_THROTTLE_ERROR_REFUSED,         // command station refused the NULL move
    LOCONET_THROTTLE_ERROR_TIMEOUT,         // no answer from the command station
    LOCONET_THROTTLE_ERROR_SEND,            // couldn't send on LocoNet (see last_send)
} LocoNetThrottleError ;

typedef struct LocoNetThrottle {
    LocoNetInterfaceHandle loconet;
    uint16_t throttle_id;           // 14-bit ID written into the slot

    LocoNetThrottleState state;
    LocoNetThrottleError error;
    LocoNetSendStatus last_send;

    uint16_t address;
    bool steal;
    uint8_t slot;
    LocoNetMessageSlotData slot_data;   // last known slot contents (speed, dirf, sound, ...)
    uint32_t functions_9_28;            // bit 0 = F9 ... bit 19 = F28 (not stored by the command station)

    int64_t state_since_ms;
    int64_t last_sent_ms;
} LocoNetThrottle ;

void loconet_throttle_init(LocoNetThrottle *t, LocoNetInterfaceHandle loconet, uint16_t throttle_id);

// Start acquiring `address`. Progress arrives through handle_message/tick.
LocoNetSendStatus loconet_throttle_acquire(LocoNetThrottle *t, uint16_t address, bool steal, int64_t now_ms);

// Feed a received message. Returns true if the throttle's state changed.
bool loconet_throttle_handle_message(LocoNetThrottle *t, const LocoNetMessageRaw *msg, int64_t now_ms);

// Timeouts and keep-alive refresh. Returns true if the state changed.
bool loconet_throttle_tick(LocoNetThrottle *t, int64_t now_ms);

// Control (only while IN_USE; otherwise LOCONET_SEND_ERROR).
// speed: LocoNet speed byte, 0 = stop, 1 = emergency stop, 2..127.
LocoNetSendStatus loconet_throttle_set_speed(LocoNetThrottle *t, uint8_t speed, int64_t now_ms);
LocoNetSendStatus loconet_throttle_set_direction(LocoNetThrottle *t, bool reverse, int64_t now_ms);
LocoNetSendStatus loconet_throttle_set_function(LocoNetThrottle *t, uint8_t function, bool on, int64_t now_ms);
bool loconet_throttle_get_function(const LocoNetThrottle *t, uint8_t function);

// Stop the loco, hand the slot back to the command station (state "common") and go IDLE.
LocoNetSendStatus loconet_throttle_release(LocoNetThrottle *t, int64_t now_ms);

const char *loconet_throttle_state_to_string(LocoNetThrottleState state);
const char *loconet_throttle_error_to_string(LocoNetThrottleError error);

#endif /* !LOCONET_THROTTLE_H */
