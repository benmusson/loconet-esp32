#ifndef LOCONET_H
#define LOCONET_H

#include <stdbool.h>
#include <stdint.h>

#include "loconet_message.h"


#define LOCONET_BAUD_RATE 16667

typedef enum LocoNetSendStatus {
    LOCONET_SEND_OK = 0,        // sent, and our echo matched
    LOCONET_SEND_COLLISION,     // echo mismatched on every attempt
    LOCONET_SEND_BUSY,          // bus never went idle long enough to start
    LOCONET_SEND_NO_ECHO,       // nothing heard back: bus disconnected or unpowered
    LOCONET_SEND_ERROR,         // invalid message or driver error
} LocoNetSendStatus ;

typedef struct LocoNetInterface LocoNetInterface;
typedef struct LocoNetInterface *LocoNetInterfaceHandle;
typedef void (*LocoNetMessageCallback)(LocoNetInterfaceHandle handle, LocoNetMessageRaw *message);
typedef LocoNetSendStatus (*LocoNetMessageSendImpl)(LocoNetInterfaceHandle handle, LocoNetMessageRaw *message);


LocoNetInterfaceHandle loconet_interface_new(void);
void loconet_interface_delete(LocoNetInterfaceHandle handle);

// Send a message. Blocks until it has been sent and verified, or has failed.
// On success the write callback, if registered, receives the message.
LocoNetSendStatus loconet_message_send(LocoNetInterfaceHandle handle, LocoNetMessageRaw *message);

void loconet_interface_register_cb_read(LocoNetInterfaceHandle handle, const LocoNetMessageCallback cb);
void loconet_interface_register_cb_write(LocoNetInterfaceHandle handle, const LocoNetMessageCallback cb);

const char *loconet_send_status_to_string(LocoNetSendStatus status);


// Byte-stream framer: feed received bytes one at a time; returns true when
// `out` holds a complete packet (checksum not yet verified). A new opcode byte
// abandons any incomplete packet, as the LocoNet spec requires.
typedef struct LocoNetFramer {
    LocoNetMessageRaw raw;
    int expected;       // total length incl. checksum; 0 = waiting for opcode, -1 = length byte pending
    bool discarding;    // skipping an over-long packet until the next opcode
} LocoNetFramer ;

void loconet_framer_reset(LocoNetFramer *framer);
bool loconet_framer_push(LocoNetFramer *framer, uint8_t byte, LocoNetMessageRaw *out);

// Total packet length implied by the opcode: 2, 4 or 6, or -1 when the second byte holds it.
int loconet_message_length_for_opcode(uint8_t opcode);


#endif /* !LOCONET_H */
