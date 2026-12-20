/* Borrowed from JMRI LnConstants class.*/

#ifndef LOCONET_MESSAGE_H
#define LOCONET_MESSAGE_H

#define LOCONET_IO_BUFFER_SIZE 16

#include <stdbool.h>
#include <stdint.h>

#include "loconet.h"

/* OPCode Definitions */
typedef enum LocoNetOPCode {
    LOCONET_OPC_GPBUSY = 0x81,
    LOCONET_OPC_GPOFF = 0x82,
    LOCONET_OPC_GPON = 0x83,
    LOCONET_OPC_IDLE = 0x85,
    LOCONET_OPC_RE_LOCORESET_BUTTON = 0x8A,
    LOCONET_OPC_LOCO_SPD = 0xa0,
    LOCONET_OPC_LOCO_DIRF = 0xa1,
    LOCONET_OPC_LOCO_SND = 0xa2,
    LOCONET_OPC_LOCO_F912 = 0xa3,
    LOCONET_OPC_SW_REQ = 0xb0,
    LOCONET_OPC_SW_REP = 0xb1,
    LOCONET_OPC_INPUT_REP = 0xb2,
    LOCONET_OPC_UNKNOWN = 0xb3,
    LOCONET_OPC_LONG_ACK = 0xb4,
    LOCONET_OPC_SLOT_STAT1 = 0xb5,
    LOCONET_OPC_CONSIST_FUNC = 0xb6,
    LOCONET_OPC_UNLINK_SLOTS = 0xb8,
    LOCONET_OPC_LINK_SLOTS = 0xb9,
    LOCONET_OPC_MOVE_SLOTS = 0xba,
    LOCONET_OPC_RQ_SL_DATA = 0xbb,
    LOCONET_OPC_SW_STATE = 0xbc,
    LOCONET_OPC_SW_ACK = 0xbd,
    LOCONET_OPC_LOCO_ADR = 0xbf,
    LOCONET_OPC_MULTI_SENSE = 0xd0, 
    LOCONET_OPC_MULTI_SENSE_LONG = 0xe0,
    LOCONET_OPC_PANEL_RESPONSE = 0xd7,
    LOCONET_OPC_PANEL_QUERY = 0xdf,
    LOCONET_OPC_LISSY_UPDATE = 0xe4,
    LOCONET_OPC_PEER_XFER = 0xe5,
    LOCONET_OPC_ALM_READ = 0xe6,
    LOCONET_OPC_SL_RD_DATA = 0xe7,
    LOCONET_OPC_IMM_PACKET = 0xed,
    LOCONET_OPC_IMM_PACKET_2 = 0xee,
    LOCONET_OPC_WR_SL_DATA = 0xef,
    LOCONET_OPC_ALM_WRITE = 0xee,
    LOCONET_OPC_MASK = 0x7f,
    LOCONET_OPC_EXP_REQ_SLOT = 0xbe,
    LOCONET_OPC_EXP_SLOT_MOVE = 0xd4,
    LOCONET_OPC_EXP_RD_SL_DATA = 0xe6,
    LOCONET_OPC_EXP_WR_SL_DATA = 0xee,
    LOCONET_OPC_MAX
} LocoNetOPCode ;

/* Bit Masks */
#define LOCONET_MASK_ANY_OPCODE     0b10000000 // Any LocoNet OPCode Mask

#define LOCONET_MASK_ADDRESS_MSB    0b00001111 // Address Mask, most significant byte
#define LOCONET_MASK_ADDRESS_LSB    0b01111111 // Address Mask, least significant byte

#define LOCONET_MASK_SW_OUTPUT      0b00010000 // Switch Output Mask 
#define LOCONET_MASK_SW_DIRECTION   0b00100000 // Switch Direction Mask

#define LOCONET_MASK_SW_REPORT_INPUT 0b01000000 // Switch Report: 1 = input feedback, 0 = output status

#define LOCONET_MASK_INPUT_CONTROL  0b01000000 // Input Report X bit (always 1)
#define LOCONET_MASK_INPUT_SOURCE   0b00100000 // Input Report I bit: sensor address LSB / switch-vs-aux input
#define LOCONET_MASK_INPUT_STATE    0b00010000 // Input Report L bit: input level

// Slot STAT1 byte
#define LOCONET_MASK_STAT1_STATE    0b00110000 // Slot state (see LocoNetSlotState), shifted by 4
#define LOCONET_MASK_STAT1_DECODER  0b00000111 // Decoder type / speed steps

// Slot DIRF byte (also OPC_LOCO_DIRF)
#define LOCONET_MASK_DIRF_DIRECTION 0b00100000 // 1 = reverse
#define LOCONET_MASK_DIRF_F0        0b00010000
#define LOCONET_MASK_DIRF_F1        0b00000001
#define LOCONET_MASK_DIRF_F2        0b00000010
#define LOCONET_MASK_DIRF_F3        0b00000100
#define LOCONET_MASK_DIRF_F4        0b00001000

// Slot SND byte (also OPC_LOCO_SND): F5..F8 in bits 0..3. OPC_LOCO_F912: F9..F12 in bits 0..3.

// Slot TRK byte
#define LOCONET_MASK_TRK_POWER      0b00000001 // 1 = track power on
#define LOCONET_MASK_TRK_RUNNING    0b00000010 // 0 = paused / emergency stop
#define LOCONET_MASK_TRK_LOCONET_1_1 0b00000100 // 1 = master implements LocoNet 1.1
#define LOCONET_MASK_TRK_PROG_BUSY  0b00001000 // 1 = programming track busy

#define LOCONET_SLOT_DATA_SIZE      14         // OPC_SL_RD_DATA / OPC_WR_SL_DATA length
#define LOCONET_SLOT_MAX            119        // highest loco slot; 0x7B fast clock, 0x7C programmer
#define LOCONET_SLOT_FAST_CLOCK     0x7B
#define LOCONET_SLOT_PROGRAMMER     0x7C


// Long Acknowledge Message
typedef struct LocoNetMessageLongAck {
    uint8_t opcode;
    uint8_t response;
} LocoNetMessageLongAck ;

// Set Loco Speed Message
typedef struct LocoNetMessageLocoSpeed {
    uint8_t slot;
    uint8_t speed; 
} LocoNetMessageLocoSpeed ;




// DIR bit: 1 = closed (normal / green), 0 = thrown (reverse / red).
typedef enum LocoNetSwitchDirection {
    LOCONET_SWITCH_DIRECTION_CLOSED = 1,
    LOCONET_SWITCH_DIRECTION_THROWN = 0
} LocoNetSwitchDirection ;

typedef enum LocoNetSwitchOutput {
    LOCONET_SWITCH_OUTPUT_ON = 1,
    LOCONET_SWITCH_OUTPUT_OFF = 0
} LocoNetSwitchOutput ;

// Request Switch (write switch state)
typedef struct LocoNetMessageSwitchRequest {
    uint16_t address;
    LocoNetSwitchDirection direction;
    LocoNetSwitchOutput output;
} LocoNetMessageSwitchRequest ;

// Request Switch State (read switch state)
typedef struct LocoNetMessageSwitchStateRequest {
    uint16_t address;
} LocoNetMessageSwitchStateRequest ;



typedef enum LocoNetInputSource {
    LOCONET_INPUT_SOURCE_AUX = 0,
    LOCONET_INPUT_SOURCE_SWITCH = 1
} LocoNetInputSource ;

typedef enum LocoNetInputState {
    LOCONET_INPUT_STATE_ON = 1,
    LOCONET_INPUT_STATE_OFF = 0
} LocoNetInputState ;

// Sensor Report (read sensor state). address is the 1-based sensor number;
// source is the I bit, which is also the address LSB.
typedef struct LocoNetMessageInputReport {
    uint16_t address;
    LocoNetInputSource source;
    LocoNetInputState state;
} LocoNetMessageInputReport ;

typedef enum LocoNetSwitchReportType {
    LOCONET_SWITCH_REPORT_OUTPUT = 0,
    LOCONET_SWITCH_REPORT_INPUT = 1
} LocoNetSwitchReportType ;

// Switch Report (OPC_SW_REP). Output reports set closed/thrown_output_on;
// input reports set source and state.
typedef struct LocoNetMessageSwitchReport {
    uint16_t address;
    LocoNetSwitchReportType type;
    bool closed_output_on;
    bool thrown_output_on;
    LocoNetInputSource source;
    LocoNetInputState state;
} LocoNetMessageSwitchReport ;


typedef enum LocoNetSlotState {
    LOCONET_SLOT_STATE_FREE = 0,
    LOCONET_SLOT_STATE_COMMON = 1,
    LOCONET_SLOT_STATE_IDLE = 2,
    LOCONET_SLOT_STATE_IN_USE = 3
} LocoNetSlotState ;

// Slot data (OPC_SL_RD_DATA / OPC_WR_SL_DATA). Bytes are kept as on the wire;
// use the LOCONET_MASK_STAT1_*, _DIRF_*, _TRK_* masks and helpers below.
typedef struct LocoNetMessageSlotData {
    uint8_t slot;
    uint8_t status;         // STAT1
    uint16_t address;       // ADR | ADR2 << 7
    uint8_t speed;          // 0 = stop, 1 = emergency stop, 2..127
    uint8_t dirf;           // direction, F0..F4
    uint8_t track;          // TRK
    uint8_t status2;        // SS2
    uint8_t sound;          // F5..F8
    uint16_t throttle_id;   // ID1 | ID2 << 7
} LocoNetMessageSlotData ;

// Direction and F0..F4 (OPC_LOCO_DIRF)
typedef struct LocoNetMessageLocoDirf {
    uint8_t slot;
    uint8_t dirf;
} LocoNetMessageLocoDirf ;

// F5..F8 (OPC_LOCO_SND)
typedef struct LocoNetMessageLocoSound {
    uint8_t slot;
    uint8_t sound;
} LocoNetMessageLocoSound ;

// Slot status update (OPC_SLOT_STAT1)
typedef struct LocoNetMessageSlotStatus {
    uint8_t slot;
    uint8_t status;
} LocoNetMessageSlotStatus ;

// Request slot data (OPC_RQ_SL_DATA)
typedef struct LocoNetMessageRequestSlotData {
    uint8_t slot;
} LocoNetMessageRequestSlotData ;

// Move slots (OPC_MOVE_SLOTS). source == destination is a NULL move (mark in use).
typedef struct LocoNetMessageMoveSlots {
    uint8_t source;
    uint8_t destination;
} LocoNetMessageMoveSlots ;

// DCC function groups sent as raw DCC packets (OPC_IMM_PACKET); F0..F8 go in slot messages.
typedef enum LocoNetDccFunctionGroup {
    LOCONET_DCC_FUNCTIONS_F9_F12,   // bits 0..3 = F9..F12
    LOCONET_DCC_FUNCTIONS_F13_F20,  // bits 0..7 = F13..F20
    LOCONET_DCC_FUNCTIONS_F21_F28,  // bits 0..7 = F21..F28
} LocoNetDccFunctionGroup ;

// Request loco address (OPC_LOCO_ADR)
typedef struct LocoNetMessageLocoAddress {
    uint16_t address;
} LocoNetMessageLocoAddress ;

static inline LocoNetSlotState loconet_slot_state(uint8_t status) {
    return (LocoNetSlotState)((status & LOCONET_MASK_STAT1_STATE) >> 4);
}

// Speed steps implied by the STAT1 decoder type: 14, 28 or 128.
static inline int loconet_slot_speed_steps(uint8_t status) {
    switch (status & LOCONET_MASK_STAT1_DECODER) {
        case 2: return 14;
        case 3:
        case 7: return 128;
        default: return 28;
    }
}



typedef struct LocoNetMessageRaw {
    union {
        uint8_t opcode;
        uint8_t data[LOCONET_IO_BUFFER_SIZE];
    };
    uint8_t checksum;
    uint8_t size;
} LocoNetMessageRaw ;

typedef enum LocoNetIOBufferStatus {
    LOCONET_BUFFER_GOOD,
    LOCONET_BUFFER_FULL,    
} LocoNetIOBufferStatus ;

typedef enum LocoNetChecksumStatus
{
    LOCONET_CHECKSUM_GOOD,
    LOCONET_CHECKSUM_BAD,
} LocoNetChecksumStatus ;

LocoNetMessageRaw loconet_message_raw_start(void);
LocoNetIOBufferStatus loconet_message_raw_add(LocoNetMessageRaw *unfinished, const uint8_t new_byte);
LocoNetChecksumStatus loconet_message_raw_verify_checksum(const LocoNetMessageRaw *unfinished);
LocoNetMessageRaw loconet_message_raw_end(LocoNetMessageRaw *unfinished);

char *loconet_opcode_to_string(uint8_t opcode);

LocoNetMessageLongAck loconet_message_long_ack_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_long_ack_serialize(const LocoNetMessageLongAck *message);

LocoNetMessageLocoSpeed loconet_message_loco_speed_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_loco_speed_serialize(const LocoNetMessageLocoSpeed *message);

LocoNetMessageSwitchRequest loconet_message_switch_request_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_switch_request_serialize(const LocoNetMessageSwitchRequest *message);

LocoNetMessageSwitchStateRequest loconet_message_switch_state_request_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_switch_state_request_serialize(const LocoNetMessageSwitchStateRequest *message);

LocoNetMessageInputReport loconet_message_input_report_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_input_report_serialize(const LocoNetMessageInputReport *message);

LocoNetMessageSwitchReport loconet_message_switch_report_deserialize(const LocoNetMessageRaw *raw);

LocoNetMessageSlotData loconet_message_slot_data_deserialize(const LocoNetMessageRaw *raw);
// opcode is LOCONET_OPC_SL_RD_DATA or LOCONET_OPC_WR_SL_DATA
LocoNetMessageRaw loconet_message_slot_data_serialize(const LocoNetMessageSlotData *message, LocoNetOPCode opcode);

LocoNetMessageLocoDirf loconet_message_loco_dirf_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_loco_dirf_serialize(const LocoNetMessageLocoDirf *message);

LocoNetMessageLocoSound loconet_message_loco_sound_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_loco_sound_serialize(const LocoNetMessageLocoSound *message);

LocoNetMessageSlotStatus loconet_message_slot_status_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_slot_status_serialize(const LocoNetMessageSlotStatus *message);

LocoNetMessageRequestSlotData loconet_message_request_slot_data_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_request_slot_data_serialize(const LocoNetMessageRequestSlotData *message);

LocoNetMessageMoveSlots loconet_message_move_slots_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_move_slots_serialize(const LocoNetMessageMoveSlots *message);

LocoNetMessageLocoAddress loconet_message_loco_address_deserialize(const LocoNetMessageRaw *raw);
LocoNetMessageRaw loconet_message_loco_address_serialize(const LocoNetMessageLocoAddress *message);

// Two-byte messages with no data: LOCONET_OPC_GPON, _GPOFF, _IDLE, _GPBUSY.
LocoNetMessageRaw loconet_message_opcode_only_serialize(LocoNetOPCode opcode);

// F9..F28 for a loco address as an OPC_IMM_PACKET DCC packet (repeated `repeats` times, 0..7).
LocoNetMessageRaw loconet_message_dcc_functions_serialize(uint16_t address, LocoNetDccFunctionGroup group,
                                                          uint8_t bits, uint8_t repeats);

#endif /* !LOCONET_MESSAGE_H */