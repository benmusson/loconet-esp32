#include <string.h>

#include "loconet_throttle.h"

static void set_state(LocoNetThrottle *t, LocoNetThrottleState state, LocoNetThrottleError error, int64_t now_ms) {
    t->state = state;
    t->error = error;
    t->state_since_ms = now_ms;
}

static LocoNetSendStatus send(LocoNetThrottle *t, LocoNetMessageRaw raw, int64_t now_ms) {
    t->last_send = loconet_message_send(t->loconet, &raw);
    if (t->last_send == LOCONET_SEND_OK) t->last_sent_ms = now_ms;
    return t->last_send;
}

void loconet_throttle_init(LocoNetThrottle *t, LocoNetInterfaceHandle loconet, uint16_t throttle_id) {
    memset(t, 0, sizeof(*t));
    t->loconet = loconet;
    t->throttle_id = throttle_id & 0x3FFF;
    t->state = LOCONET_THROTTLE_IDLE;
}

LocoNetSendStatus loconet_throttle_acquire(LocoNetThrottle *t, uint16_t address, bool steal, int64_t now_ms) {
    t->address = address;
    t->steal = steal;
    t->slot = 0;
    t->functions_9_28 = 0;
    memset(&t->slot_data, 0, sizeof(t->slot_data));

    const LocoNetMessageLocoAddress m = { .address = address };
    LocoNetSendStatus st = send(t, loconet_message_loco_address_serialize(&m), now_ms);
    if (st == LOCONET_SEND_OK) set_state(t, LOCONET_THROTTLE_REQUESTING, LOCONET_THROTTLE_ERROR_NONE, now_ms);
    else set_state(t, LOCONET_THROTTLE_FAILED, LOCONET_THROTTLE_ERROR_SEND, now_ms);
    return st;
}

// Write our throttle ID into the slot (best effort: failure doesn't affect control).
static void write_throttle_id(LocoNetThrottle *t, int64_t now_ms) {
    LocoNetMessageSlotData d = t->slot_data;
    d.throttle_id = t->throttle_id;
    d.status = (d.status & ~LOCONET_MASK_STAT1_STATE) | (LOCONET_SLOT_STATE_IN_USE << 4);
    if (send(t, loconet_message_slot_data_serialize(&d, LOCONET_OPC_WR_SL_DATA), now_ms) == LOCONET_SEND_OK) {
        t->slot_data.throttle_id = t->throttle_id;
    }
}

static void become_in_use(LocoNetThrottle *t, int64_t now_ms) {
    set_state(t, LOCONET_THROTTLE_IN_USE, LOCONET_THROTTLE_ERROR_NONE, now_ms);
    if (t->slot_data.throttle_id != t->throttle_id) write_throttle_id(t, now_ms);
}

static bool handle_slot_data(LocoNetThrottle *t, const LocoNetMessageSlotData *d, int64_t now_ms) {
    const LocoNetSlotState slot_state = loconet_slot_state(d->status);

    switch (t->state) {
    case LOCONET_THROTTLE_REQUESTING:
        if (d->address != t->address || d->slot > LOCONET_SLOT_MAX) return false;
        t->slot = d->slot;
        t->slot_data = *d;

        if (slot_state == LOCONET_SLOT_STATE_IN_USE) {
            if (d->throttle_id == t->throttle_id || t->steal) {
                // Ours already (e.g. we rebooted), or taking it over: use it as is.
                become_in_use(t, now_ms);
            } else {
                set_state(t, LOCONET_THROTTLE_FAILED, LOCONET_THROTTLE_ERROR_IN_USE, now_ms);
            }
            return true;
        }

        {
            // Free, common or idle: claim it with a NULL move.
            const LocoNetMessageMoveSlots m = { .source = d->slot, .destination = d->slot };
            if (send(t, loconet_message_move_slots_serialize(&m), now_ms) == LOCONET_SEND_OK) {
                set_state(t, LOCONET_THROTTLE_CLAIMING, LOCONET_THROTTLE_ERROR_NONE, now_ms);
            } else {
                set_state(t, LOCONET_THROTTLE_FAILED, LOCONET_THROTTLE_ERROR_SEND, now_ms);
            }
        }
        return true;

    case LOCONET_THROTTLE_CLAIMING:
        if (d->slot != t->slot) return false;
        t->slot_data = *d;
        if (slot_state == LOCONET_SLOT_STATE_IN_USE && d->address == t->address) {
            become_in_use(t, now_ms);
            return true;
        }
        return false;

    case LOCONET_THROTTLE_IN_USE:
        if (d->slot != t->slot) return false;
        t->slot_data = *d;
        if (d->address != t->address || slot_state != LOCONET_SLOT_STATE_IN_USE ||
            (d->throttle_id != 0 && d->throttle_id != t->throttle_id)) {
            // Freed, purged, reassigned, or another throttle wrote its ID (a steal).
            set_state(t, LOCONET_THROTTLE_LOST, LOCONET_THROTTLE_ERROR_NONE, now_ms);
            return true;
        }
        return false;

    default:
        return false;
    }
}

bool loconet_throttle_handle_message(LocoNetThrottle *t, const LocoNetMessageRaw *msg, int64_t now_ms) {
    if (msg->size < 2) return false;

    switch ((LocoNetOPCode)msg->opcode) {
    case LOCONET_OPC_SL_RD_DATA:
    case LOCONET_OPC_WR_SL_DATA:
        if (msg->size < LOCONET_SLOT_DATA_SIZE || msg->data[1] != LOCONET_SLOT_DATA_SIZE) return false;
        {
            const LocoNetMessageSlotData d = loconet_message_slot_data_deserialize(msg);
            return handle_slot_data(t, &d, now_ms);
        }

    case LOCONET_OPC_LONG_ACK: {
        const LocoNetMessageLongAck ack = loconet_message_long_ack_deserialize(msg);
        if (ack.response != 0) return false;    // 0 = refused / no slot
        if (t->state == LOCONET_THROTTLE_REQUESTING && ack.opcode == LOCONET_OPC_LOCO_ADR) {
            set_state(t, LOCONET_THROTTLE_FAILED, LOCONET_THROTTLE_ERROR_NO_FREE_SLOT, now_ms);
            return true;
        }
        if (t->state == LOCONET_THROTTLE_CLAIMING && ack.opcode == LOCONET_OPC_MOVE_SLOTS) {
            set_state(t, LOCONET_THROTTLE_FAILED, LOCONET_THROTTLE_ERROR_REFUSED, now_ms);
            return true;
        }
        return false;
    }

    // Keep our view in step with other throttles sharing (or having stolen) the slot.
    case LOCONET_OPC_LOCO_SPD:
        if (t->state == LOCONET_THROTTLE_IN_USE && msg->data[1] == t->slot) t->slot_data.speed = msg->data[2];
        return false;
    case LOCONET_OPC_LOCO_DIRF:
        if (t->state == LOCONET_THROTTLE_IN_USE && msg->data[1] == t->slot) t->slot_data.dirf = msg->data[2];
        return false;
    case LOCONET_OPC_LOCO_SND:
        if (t->state == LOCONET_THROTTLE_IN_USE && msg->data[1] == t->slot) t->slot_data.sound = msg->data[2];
        return false;
    case LOCONET_OPC_SLOT_STAT1:
        if (t->state == LOCONET_THROTTLE_IN_USE && msg->data[1] == t->slot) {
            t->slot_data.status = msg->data[2];
            if (loconet_slot_state(msg->data[2]) != LOCONET_SLOT_STATE_IN_USE) {
                set_state(t, LOCONET_THROTTLE_LOST, LOCONET_THROTTLE_ERROR_NONE, now_ms);
                return true;
            }
        }
        return false;

    default:
        return false;
    }
}

bool loconet_throttle_tick(LocoNetThrottle *t, int64_t now_ms) {
    switch (t->state) {
    case LOCONET_THROTTLE_REQUESTING:
    case LOCONET_THROTTLE_CLAIMING:
        if (now_ms - t->state_since_ms > LOCONET_THROTTLE_TIMEOUT_MS) {
            set_state(t, LOCONET_THROTTLE_FAILED, LOCONET_THROTTLE_ERROR_TIMEOUT, now_ms);
            return true;
        }
        return false;

    case LOCONET_THROTTLE_IN_USE:
        if (now_ms - t->last_sent_ms > LOCONET_THROTTLE_REFRESH_MS) {
            loconet_throttle_set_speed(t, t->slot_data.speed, now_ms);
        }
        return false;

    default:
        return false;
    }
}

LocoNetSendStatus loconet_throttle_set_speed(LocoNetThrottle *t, uint8_t speed, int64_t now_ms) {
    if (t->state != LOCONET_THROTTLE_IN_USE) return LOCONET_SEND_ERROR;
    const LocoNetMessageLocoSpeed m = { .slot = t->slot, .speed = speed & 0x7F };
    LocoNetSendStatus st = send(t, loconet_message_loco_speed_serialize(&m), now_ms);
    if (st == LOCONET_SEND_OK) t->slot_data.speed = m.speed;
    return st;
}

static LocoNetSendStatus send_dirf(LocoNetThrottle *t, uint8_t dirf, int64_t now_ms) {
    const LocoNetMessageLocoDirf m = { .slot = t->slot, .dirf = dirf & 0x3F };
    LocoNetSendStatus st = send(t, loconet_message_loco_dirf_serialize(&m), now_ms);
    if (st == LOCONET_SEND_OK) t->slot_data.dirf = m.dirf;
    return st;
}

LocoNetSendStatus loconet_throttle_set_direction(LocoNetThrottle *t, bool reverse, int64_t now_ms) {
    if (t->state != LOCONET_THROTTLE_IN_USE) return LOCONET_SEND_ERROR;
    uint8_t dirf = t->slot_data.dirf & ~LOCONET_MASK_DIRF_DIRECTION;
    if (reverse) dirf |= LOCONET_MASK_DIRF_DIRECTION;
    return send_dirf(t, dirf, now_ms);
}

bool loconet_throttle_get_function(const LocoNetThrottle *t, uint8_t f) {
    if (f == 0) return t->slot_data.dirf & LOCONET_MASK_DIRF_F0;
    if (f <= 4) return t->slot_data.dirf & (1 << (f - 1));
    if (f <= 8) return t->slot_data.sound & (1 << (f - 5));
    if (f <= LOCONET_THROTTLE_MAX_FUNCTION) return t->functions_9_28 & (1UL << (f - 9));
    return false;
}

LocoNetSendStatus loconet_throttle_set_function(LocoNetThrottle *t, uint8_t f, bool on, int64_t now_ms) {
    if (t->state != LOCONET_THROTTLE_IN_USE || f > LOCONET_THROTTLE_MAX_FUNCTION) return LOCONET_SEND_ERROR;

    if (f <= 4) {
        const uint8_t bit = (f == 0) ? LOCONET_MASK_DIRF_F0 : (1 << (f - 1));
        return send_dirf(t, on ? (t->slot_data.dirf | bit) : (t->slot_data.dirf & ~bit), now_ms);
    }

    if (f <= 8) {
        const uint8_t bit = 1 << (f - 5);
        const LocoNetMessageLocoSound m = {
            .slot = t->slot,
            .sound = (on ? (t->slot_data.sound | bit) : (t->slot_data.sound & ~bit)) & 0x0F,
        };
        LocoNetSendStatus st = send(t, loconet_message_loco_sound_serialize(&m), now_ms);
        if (st == LOCONET_SEND_OK) t->slot_data.sound = m.sound;
        return st;
    }

    // F9..F28: DCC packets through the command station.
    uint32_t fns = t->functions_9_28;
    if (on) fns |= (1UL << (f - 9));
    else fns &= ~(1UL << (f - 9));

    LocoNetDccFunctionGroup group;
    uint8_t bits;
    if (f <= 12)      { group = LOCONET_DCC_FUNCTIONS_F9_F12;  bits = fns & 0x0F; }
    else if (f <= 20) { group = LOCONET_DCC_FUNCTIONS_F13_F20; bits = (fns >> 4) & 0xFF; }
    else              { group = LOCONET_DCC_FUNCTIONS_F21_F28; bits = (fns >> 12) & 0xFF; }

    LocoNetSendStatus st = send(t, loconet_message_dcc_functions_serialize(t->address, group, bits, 4), now_ms);
    if (st == LOCONET_SEND_OK) t->functions_9_28 = fns;
    return st;
}

LocoNetSendStatus loconet_throttle_release(LocoNetThrottle *t, int64_t now_ms) {
    if (t->state != LOCONET_THROTTLE_IN_USE) {
        set_state(t, LOCONET_THROTTLE_IDLE, LOCONET_THROTTLE_ERROR_NONE, now_ms);
        return LOCONET_SEND_OK;
    }

    loconet_throttle_set_speed(t, 0, now_ms);

    const LocoNetMessageSlotStatus m = {
        .slot = t->slot,
        .status = (t->slot_data.status & ~LOCONET_MASK_STAT1_STATE) | (LOCONET_SLOT_STATE_COMMON << 4),
    };
    LocoNetSendStatus st = send(t, loconet_message_slot_status_serialize(&m), now_ms);
    set_state(t, LOCONET_THROTTLE_IDLE, LOCONET_THROTTLE_ERROR_NONE, now_ms);
    return st;
}

const char *loconet_throttle_state_to_string(LocoNetThrottleState state) {
    switch (state) {
    case LOCONET_THROTTLE_IDLE: return "idle";
    case LOCONET_THROTTLE_REQUESTING: return "requesting";
    case LOCONET_THROTTLE_CLAIMING: return "claiming";
    case LOCONET_THROTTLE_IN_USE: return "in_use";
    case LOCONET_THROTTLE_FAILED: return "failed";
    case LOCONET_THROTTLE_LOST: return "lost";
    default: return "unknown";
    }
}

const char *loconet_throttle_error_to_string(LocoNetThrottleError error) {
    switch (error) {
    case LOCONET_THROTTLE_ERROR_NONE: return "none";
    case LOCONET_THROTTLE_ERROR_NO_FREE_SLOT: return "no_free_slot";
    case LOCONET_THROTTLE_ERROR_IN_USE: return "in_use";
    case LOCONET_THROTTLE_ERROR_REFUSED: return "refused";
    case LOCONET_THROTTLE_ERROR_TIMEOUT: return "timeout";
    case LOCONET_THROTTLE_ERROR_SEND: return "send_failed";
    default: return "unknown";
    }
}
