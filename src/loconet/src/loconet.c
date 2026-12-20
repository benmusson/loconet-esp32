#include <stdlib.h>

#include "loconet.h"

typedef struct LocoNetInterface {
    LocoNetMessageCallback read_callback;
    LocoNetMessageCallback write_callback;
    LocoNetMessageSendImpl send;
} LocoNetInterface ;

LocoNetInterfaceHandle loconet_interface_new(void) {
    return calloc(1, sizeof(LocoNetInterface));
}

void loconet_interface_delete(LocoNetInterfaceHandle handle) {
    free(handle);
}

LocoNetSendStatus loconet_message_send(LocoNetInterfaceHandle handle, LocoNetMessageRaw *message) {
    if (!handle || !handle->send) return LOCONET_SEND_ERROR;
    return handle->send(handle, message);
}

void loconet_interface_register_cb_read(LocoNetInterfaceHandle handle, const LocoNetMessageCallback cb) {
    handle->read_callback = cb;
}

void loconet_interface_register_cb_write(LocoNetInterfaceHandle handle, const LocoNetMessageCallback cb) {
    handle->write_callback = cb;
}

const char *loconet_send_status_to_string(LocoNetSendStatus status) {
    switch (status) {
        case LOCONET_SEND_OK: return "ok";
        case LOCONET_SEND_COLLISION: return "collision";
        case LOCONET_SEND_BUSY: return "busy";
        case LOCONET_SEND_NO_ECHO: return "no_echo";
        default: return "error";
    }
}


/* Packet length from opcode bits 6..5: 00 = 2 bytes, 01 = 4, 10 = 6, 11 = variable (in byte 2). */
int loconet_message_length_for_opcode(uint8_t opcode) {
    switch (opcode & 0x60) {
        case 0x00: return 2;
        case 0x20: return 4;
        case 0x40: return 6;
        default: return -1;
    }
}

void loconet_framer_reset(LocoNetFramer *framer) {
    framer->raw = loconet_message_raw_start();
    framer->expected = 0;
    framer->discarding = false;
}

bool loconet_framer_push(LocoNetFramer *framer, uint8_t byte, LocoNetMessageRaw *out) {
    if (byte & LOCONET_MASK_ANY_OPCODE) {
        // An opcode always starts a new packet, abandoning any partial one.
        framer->raw = loconet_message_raw_start();
        framer->discarding = false;
        framer->expected = loconet_message_length_for_opcode(byte);
        loconet_message_raw_add(&framer->raw, byte);
        return false;
    }

    if (framer->discarding || framer->expected == 0) {
        return false;   // data byte with no packet in progress
    }

    loconet_message_raw_add(&framer->raw, byte);

    if (framer->expected < 0 && framer->raw.size == 2) {
        // Variable-length packet: this byte is the total length.
        if (byte < 3 || byte > LOCONET_IO_BUFFER_SIZE) {
            framer->discarding = true;
            framer->expected = 0;
            return false;
        }
        framer->expected = byte;
    }

    if (framer->expected > 0 && framer->raw.size >= framer->expected) {
        *out = loconet_message_raw_end(&framer->raw);
        framer->raw = loconet_message_raw_start();
        framer->expected = 0;
        return true;
    }
    return false;
}
